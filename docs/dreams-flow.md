# Pinball Dreams' game flow, from the GOG release (notes for the native engine)


The Dreams tables used to run on Party Land's engine, so they could not start without Pinball
Fantasies' files. They now run on a game flow of their own (`DreamsGame`, `DreamsScreen`), written
from the GOG release's `PD.EXE` (Pinball Dreams Deluxe, `DREAMS1/`) and the 1993 listing; the engine's data is still at
1993's addresses, with Deluxe's translated into them. This page keeps what was found on the way.

## Why not a stand-in for TABLE1.PRG

A fixed Dreams game was played while stretches of `TABLE1.PRG` were overwritten with zeros and
`0xff` (a scratch tool, not kept). A large part of Party Land's data segment changed the game, so
what Dreams takes from it is not a few tables that could be written out: it is Party Land's whole
flow (its scripts, the display, the players). That is what `DreamsGame` replaces.

## Getting at the GOG program (what was tried, to repeat it)

- The installer (`gog_pinball_dreams_deluxe_*.sh`) is a zip after a shell stub; inside, `data/noarch/data/game.gog`
  is a raw disc image (MODE2/2352: a sector's 2048 bytes are at +24). The game's own import reads it
  (`core/CdImage`); for a one-off, a short ISO9660 reader is enough. `DREAMS1/` holds `PD.EXE` (77 KB)
  and the table files; `DELUXE/` the front end (`DDPCMAIN.EXE`, `SELECT.VGA`, the `.SDR` drivers).
- `python3 re/disasm.py <DREAMS1 folder> <out>` lists it (it needs `ndisasm`): one code segment `0000`,
  data segments `0570` (colours, 13520 bytes), `08bd` (data, 39600) and `1268`.
- `re/align.py` lines its code up with 1993's (copy the two `PD_EXE_seg0000.asm` to
  `TABLE1_seg0000.asm` in two folders and run `python3 re/align.py 1 1 <1993 folder> <Deluxe folder> <out>`):
  5810 of 11384 instructions line up, and the routines the referee (`tools/oracle/dreams.cpp`) calls are
  found in Deluxe:

| routine | 1993 | Deluxe |
| --- | --- | --- |
| ball: three steps and the picture | `1115` | `1164` |
| nudge | `11d3` | `1233` |
| plunger | `131e` | `1387` |
| rules | `1476` | `14f9` |
| new game's set-up | `0fe0` | `0ff2` |
| table 1 / 2 / 3 / 4 set-ups | `07a9` `0901` `0a59` `0bb7` | `0788` `08ec` `0a50` `0bba` |

  The flow code (1993 `1639`-`1ac9`, which holds the ball lost, bonus and next player at `15f4`) lines up
  in long runs too (`1639`→`15f4`, `170e`→`1674`, `1738`→`1699`, `1870`→`17c3`, `1931`→`189a`).
  `1dba` (listing the flippers' shapes) and `1dda` (indexing the map) are not matched by the line-up and
  have to be found by hand.

So the referee can be pointed at the Deluxe program: its routines exist, at other addresses, and the
data it works on is `PdDeluxe.inc`'s layout (`08bd` against 1993's `0a59`). It is, for the ball and the
rules (docs/dreams.md, "The referee on Deluxe's `PD.EXE`"); the flow is not yet. Found by hand there:
Deluxe's `1a45` (`1dba`), `1a68` (`1dda`), `4aa0` (the letter, `2a9e`) and `4a55` (the waits).

## The state machine

`PD.EXE` is a loop: `ds:8f5f` is the state (0 to 15), and the loop at `pd:0055` calls
`[801b + 2 * (state & 15)]` over and over (1993's table: `45c7 01b8 01d1 0548 04fb 0682 1639 1926 12dd 126d
1ac9 5330 1ac2 1ac2 1ac2 1ac2`). A handler does its work, sets the next state and returns, but inside a
state it may run its own loops that wait for the picture (`pd:2a14`, with a count of frames in AX) and
draw (`pd:4b3e`). Written natively, each of those loops is a small state of its own with a frame counter.

Addresses are 1993's, and Deluxe's in the second column: read from Deluxe's own jump table (`ds:8188` in its
data segment `08bd`; **its state variable is `ds:8a8a`**, not `8f5f`). Deluxe's table is
`4f39 009f 00eb 04e6 041f 0653 15f4 1883 1338 12cd 1a34 1a2d 4c91 1a2d 1a2d 1a2d`.

| state | 1993 | Deluxe | what it is |
| --- | --- | --- | --- |
| 0 | `45c7` | `4f39` | 1993: the program's own **table chooser** (keys 1 to 4 set the table, `9bdf`). Deluxe: only sets the state to 10 (leave): the front end (`DDPCMAIN`) chooses. Not needed natively |
| 1 | `01b8` | `009f` | tables' set-up once (`06c3` loads the table's maps and picture, `0731` the lists, `0e08`, `1dba` flipper shapes, `106e`), then state 2 |
| 2 | `01d1` | `00eb` | **attract**: a demo ball plays (ball, picture and scores shown), keys 1 to 8 choose the players' number (`0313`), Esc asks to quit (`039d`); once a game is chosen: the table's lamp tour, then the new game (`0d26`) and first ball (`0fe0`), state 3 |
| 3 | `0548` | `04e6` | **serve**: the ball set at the plunger, the "player n" jingle and message (`05ed`) while waiting, then the ball is playable (state 5) |
| 4 | `04fb` | `041f` | a ball put back at its start (a locked ball released): it settles, then as 3 |
| 5 | `0682` | `0653` | **play**, a frame: a tick (`9bb8`), `13b2`, ball (`1115`), nudge (`11d3`), plunger (`131e`), rules (`1476`), the draw; the ball drained (`8f94`) to state 6; Esc to the pause |
| 6 | `1639` | `15f4` | **ball lost**: the ball's last frames (16 of `1115` and the draw), the player's bonus counted (`17d5`: bonus x multiplier counted down on the display, one jingle step each), then the next ball (`185f`: `0fe0`) or the next player, or after the last of the last player state 7 |
| 7 | `1926` | `1883` | **game over**: each player's score shown in turn (`1a64`, `1964`), best-score check and name entry (`0e45`, `1c48`), then state 2. Esc asks to quit here too, as in the attract mode (Deluxe's `2a6`, called from `1917` and `195f`), then state 0 |
| 8 | `12dd` | `1338` | **pause**: waits until a key is pressed, then back to 5 (Esc asks to quit) |
| 9 | `126d` | `12cd` | **tilt**: the ball runs on with the flippers dead until it drains (`8f94`), then state 6 |
| 10 | `1ac9` | `1a34` | leaves the program |
| 11 | `5330` | `1a2d` | 1993: the **presents / title screen** (`538a`, `53b4`, `55b3`, until a key). Deluxe: only goes to state 1. Not needed natively |
| 12 | `1ac2` | `4c91` | 1993: goes to state 1. Deluxe: shows a message then state 11 (a start-up screen). Not needed natively |

So the native flow is states 1 to 9. In 1993 the program also carried its own front end (0, 11, 12); in Deluxe
that is gone, which is the shape the native engine takes too (the anthology menu chooses the table).

Smaller routines read:

- **New game** (`0d26`, Deluxe `0d41`): clears the best-score display lines at `6612`, copies four words from `6517`
  to the two players' display records, zeroes each of the eight players' records (`89b8` + n * `98h`, 24 bytes: score,
  bonus, and the like, `0dcc`), then the current record is the first (`64e0` = `89b8`, `64de` = 0), `9be0` = 3,
  `9be1` = 0 (ball number), `8f6e` and `91b5` = 0.
- **New ball** (`0fe0`, Deluxe `0ff2`): the ball put at the table's start (`91b6`, `91ba`, the dot places shifted
  right by 3 into `9c26`, `9c29`), speed 0, the flags cleared (`8f93`, `8f94`, `8f95`, `9c36`, `9bf0`, `8e93` not
  tilted, `9bfd`), then the table's own resets: `1ad9`, `1b23` (ball to start), `1c1b`, `1c6c` (objects' flags),
  `3336`, `42fb`, `2c4f`, `1d67`. `PdRules::resetBall` covers the rules' share of this.
- **Object flags** (`1c48`): runs the lists at `8982` and clears each object's bit 1 and its byte +1 (the table's
  event objects reset between games).
- **Best scores** (`0e45`): the table's four best at `86d5 + table * 24h`, each a three-letter name and six bytes of
  packed digits, laid out as text on the best-scores screen (the display strings at `66ef`, `6704`, `6719`, `672e`).
- **Player keys** (`0313`): in the attract mode and the game-over screens the keys 1 to 8 set `64df` to n - 1.

The routines that draw or wait (`2b96`, `2a14`, `2c01`, `4b3e`, `2eb3` which prints the message `di` points at,
`5e86`) are video and timing, which the native engine replaces; the oracle makes them return at once.

## Variables the flow uses (1993's data segment `0a59`; guessed from use, to be checked)

| address | meaning |
| --- | --- |
| `8f5f` | the state |
| `8f94` | the ball has drained (set by the ball, read by state 5 and 9) |
| `8e93` | tilted (the ball is dead) |
| `8f62`, `8f6d`, `8f6e`, `8f6f` | a ball locked away / held in a hole / extra ball owed / the ball restored (state 6 puts it back at `189b`) |
| `64de` | the player now playing (from 0) |
| `64df` | the last player's number (from 0): `ff` means no game is on; keys 1 to 8 set it (`0313`) |
| `64e0`, `64e3` | pointer to the current player's record and the table of those pointers; a record holds the score at +8 on, the bonus at +10h |
| `9be1`, `64fd` | the ball number (from 0) and the balls in a game |
| `9b91` | the keys, a byte each; bit tests such as `0x200`, `0x807`... say which (Esc, the digits 1 to 8) |
| `9bb8` | the frame counter; `9bf0`, `9bb4/9bb6` scroll of the screen |
| `8769`, `876a` | the effect and the jingle asked for (`ff` none), as `DreamsTable` already reads them |
| `7c4a`, `9211`, `7c30` | draw flags: which of the picture's layers to repaint |

## To do

- Read `13b2` (called each play frame), `13fa` (the demo's scroll), `1ad9`, `1c1b`, `1d67`, `3336`, `42fb`, `2c4f`
  (the new ball's resets), the bonus count's sounds (`42b6`), the quit question (`039d`) and the name entry (the
  part of `1926` after `19ae`, and `4363`).
- Find where the pieces of Deluxe's flow that are not lined up are (set-up `106e`, the ball's resets).
- Write each state's frame-by-frame behaviour as the table for the native `DreamsGame`, with Deluxe's addresses
  (data `08bd`, state at `8a8a`).

## The flow referee (started)

`ORACLE_FLOW=1 encore-oracle-dreams <folder> <seeds> <rounds> <table>` runs a game's flow in both
programs. Each round starts a game for 1 to 4 players in `DreamsGame` and in PD.EXE (`0d26`, `0fe0`),
puts both in the same random turn (player, ball, scores, bonus, multiplier, held bonus, extra ball,
tilt), drains the ball, and runs PD.EXE's ball-lost state (`pd:1639`, Deluxe's `15f4`) to its end beside
`DreamsGame`'s frames until the next ball is served or the game is over. It compares the number of
frames waited, the next state (ball or game over), and the whole data segment (not the sprites and draw
requests, the record pointer, the state, the scroll, the clock, or the sound asked for: those belong to
the next state or the picture). `ORACLE_WAITS=1` prints PD.EXE's waits and where they were called from,
and ours; `ORACLE_ALL=1` every difference.

What it has found and fixed (the ball-lost flow now agrees with both programs, on all four tables, 3 seeds of
24 rounds each, 1993 and Deluxe alike):

- the wait after a ball is lost (`pd:16cf`) is 70 times two frames, not 70; no lamp moves during the ball's
  last frames or that wait (only the bonus count calls the lamps' routine, `pd:2c01`);
- the ball runs on for 17 frames, not 16 (both programs call its frame 17 times);
- each time round the bonus count (`pd:3049`) begins with its wait;
- a new game (`pd:0d26`, `pd:1d22`) was almost nothing in `PdRules::newGame`: it now clears the players'
  records, every object's flags, the timers, sets the display, the first player and the counters;
- the next ball is put back while the record pointer is still the last player's, so it is the ball just lost
  whose bonus is cleared (`pd:1b57`), not the next player's; the serve takes the record;
- 1993's `pd:1867` draws the ball and all layers again after a new ball; Deluxe's `pd:17c0` does not;
- the millions' adder (`pd:42b6`) leaves the idle texts' wait alone; the score adder `pd:422b` resets it.

The game over (state 7, `pd:1926`, Deluxe's `1883`; with `ORACLE_OVER=1`) agrees on all four tables with both
programs, for 1 to 4 players, as to its frames (4 rounds of each player, last first, 70 frames the score and
17 the next text, 87 a time), the state it ends in (the attract mode) and the data (not the program's scratch:
the name entry's registers, the loop counters, the scroll, the idle timer and each record's tail, which a new
game clears). Ours had one round of 105 frames each, first player first, and asked for names after the
scores; it now asks for them first (`pd:1a64`), shows the best scores' text (`pd:0e45`), and a key from 1 to 8
starts a new game while the scores are shown (`pd:0313`). The best scores a table keeps, which the attract
mode never showed, are put into the program's table and texts; one with none kept has the program's own.

The serve (state 3, `pd:0548`, Deluxe's `pd:04e6`; `ORACLE_SERVE=1`): the plunger is pulled and let go on a schedule in
both programs and the state is compared when the ball is out of the lane. On the 1993 files tables 3 and 4 agree
completely (65 serves each), and Ignition and Water apart from a few switch flags at the frame the ball leaves the lane.
Deluxe's files give the same result as the 1993 files, table by table.

What it found: `pd:0fe0` takes one frame of lamps for each standing target it puts up (a number per table: 5, 8, 0, 0 on
Ignition, Water, Beat Box, Nightmare), then the waits (45, 130, 45 frames; Deluxe 105, 180, 45), the lamps and the
message for 70 frames, and in Deluxe a wait of 15 before the ball is drawn. It runs a second time at the serve's start
(a held bonus its first run kept goes then); the ball takes one frame before the loop, and in Deluxe, whose lane begins
in a frame of the wait, the loop's first frame too; the flashing counter `91b4` is not reset.

The pre-loop frame has no plunger (`pd:131e` is the loop's own). Not understood: the switch flags at the exit on
Ignition and Water.

A locked ball's return (`pd:189b`, with a ball locked in a random lock of the turn) agrees on all four tables with both
programs. It ends the stage in the play state, with the rest of the frame left to the next one. The 1993 program
leaves the ball drained there (`8f94`), so that its next frame loses the ball again; Deluxe clears it, and ours does
as Deluxe, so that the flag is not compared on 1993's files.

Not compared: the sprites and draw requests, the record pointer, the state, the scroll, the clock and the sound
asked for (the next state's own, or the picture's). Not yet covered by the referee: the serve (state 3), the
name entry for a best score, the pause, the attract mode. The tilt's state (`pd:126d`) is ported from
the listing, not yet checked: on a tilt the objects' flags and the bonus's upper part are cleared (`pd:1c48`), and the
loop that runs until the ball drains does not run the rules, only the lanes' look-ups, the lamps and the objects' timers.

## A game chosen in the attract mode (pd:01d1, Deluxe's pd:00eb)

The key is read at the start of the attract loop's turn (`pd:0313`; Deluxe's `pd:021c`), which sets `64df` to the players
(from 0; `ff` is none). That turn is finished as ever, and then: the message at `6659` (Deluxe's `669f`), a wait of **5 frames**
(Deluxe adds **35**), and the scroll loop: each turn a frame of the lamps (`2c01`) and the scroll's step (`pd:13fa`, Deluxe's
`pd:1467`: `9bb0:9bb2` += **0x4000** a turn on 1993's, **0xc000** on Deluxe's) until it has reached 0x29e000. Then four more moves
of the lamps, which wait for nothing, the new game (`0d26`), the first ball (`0fe0`) and state 3. From the key to the first ball
that is **97 frames on Deluxe** (as the attract's scroll stands at 0x2000; 1993's takes about three times as many in the loop).
It goes on in the memory the attract mode left, not from a fresh one: the lamps' flags and the tour's pointers are as the tour
had them.

`DreamsGame::chooseGame/chooseFrame` do the same. The referee (`--replay`, the start stage, on Deluxe's files) agrees on the
frames, and on the data but for 15 bytes: the demo ball's leftovers (`9214..921a`, `9c01..9c0d`, `9c45..9c49`) and the
attract flag `8e8d`, which ours has no demo ball to make. A game begun from the game-over screens (state 7, `pd:0313` there too)
is not this path and still begins at once; it is not refereed.

## The attract mode's tour (pd:03ce, Deluxe pd:02d7)

Ported as `PdRules::attractBegin/attractFrame`: the objects lit one after another with their messages (Ignition),
the screen scrolling down and up the table, then the lamps' tour. Referee stage `ORACLE_ATTRACT=1`: 30000 frames
agree on all four tables of 1993's PD.EXE and of Deluxe's (the harness first runs the program's own flag clearing,
pd:1c48 / Deluxe pd:294e, as `attractBegin` does it). The tilt state's frame (`ORACLE_TILT=<frame>`) agrees on all
tables, both programs.

The serve's switch flags (found and fixed): the lamps' shown bytes of the previous player's record (`89e4`, `8bac`)
differed in a few rounds. Two causes. The frame counter `9bb8` is not ticked by the frame before the loop
(pd:0594); ours ticked it twice too many, which put the lamps' blinking out of phase (the referee had masked it).
And the player's record is switched (pd:0559) after the lead frames' last lamp frame, not before it.

## Deluxe's rules on random play (found by 20 seeds of 6000 frames; now agree on all four tables)

- An object's hits are counted against a number the table's set-up leaves (`[844c]`: 9, 4, 1, 1), not 1993's 9
  (`PdRules::countObject`).
- When the count is reached Deluxe pushes the list's first item (3eh further on in its memory) instead of the list,
  so an object or a flagged item is taken for a sequence (pd:34db). The port does the same, at the place the item
  has in our memory.
- The list's first item may be the list's end (`ffff`, Beat Box and Nightmare): it is pushed as it is, not moved.
- Beat Box: the prize wheel hangs the random pushes (a harness artifact, reported as "ended").
