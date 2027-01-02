# Pinball Dreams 2

GOG's *Pinball Dreams Deluxe* disc carries Pinball Dreams 2 in `DREAMS2/`: Neptune (`TABLE2M.UND`), Safari (`.SFR`),
Revenge of the Robot Warriors (`.MNG`) and Stall Turn (`.STT`), in that order (table 0 to 3 in `PD2.EXE`, F5 to F8 in Deluxe's
menu), run by `PD2.EXE`. This page is the port's working notes
(status: **the four tables play; the referee agrees with `PD2.EXE` over the runs below**). The roadmap item is "Support for Pinball Dreams 2".

Rule: Dreams 2 is its own release. It is offered only to a player who imported `DREAMS2/`; it is never made from the
1993 files or from Deluxe's `PD.EXE`. (`Pd2.inc` and `Pd2Setup.inc` are maps made offline; at run time only
`DREAMS2/PD2.EXE` and its files are read.)

## What `PD2.EXE` is

The same build as Deluxe's `PD.EXE`: four segments of nearly the same sizes (code 21,680 bytes against 22,272; colours
13,376 against 13,520; data 39,616 against 39,600; sounds 978), 98.3% of the code's instructions lining up (numbers taken
out), and none of the differences in `3000-3fff`, the rules' common part. What differs is about 570 instructions, in
`4000-5fff` (the tables' own handlers and the flow) and a few elsewhere.

## The line-up, and what is made from it

- `re/genpd.py` takes the program's names now; `re/genpd2.py` runs it on 1993's `PD.EXE` and `PD2.EXE` and writes
  `src/engine/dreams/Pd2.inc` (`PD2_RUN`, `PD2_FIX`, `PD2_CODE`, the sounds, the ball). Run it with the 1993 `DREAMS`
  folder and `DREAMS2`; it places 36,154 of 1993's 40,816 data bytes in 87 runs, with 1,545 addresses to put back and 76
  stretches of code.
- The small sound block is Deluxe's, with the four tables' effects lists of their own (the words at `3ba`: `1ce`, `21a`,
  `266`, `2b6`); the main tunes are Deluxe's too. The jingle lists and the tunes of `PD2_KEPT` are 1993's, a stand-in until
  PD2's own are found. The ball's picture is PD2's own (`1074a` in the image), found by its shape.
- `re/genpd2setup.py` reads the four table set-ups (`pd:0780`, `08e4`, `0a48`, `0bb2` in `PD2.EXE`: runs of
  `mov word [mem], imm`, a `lea si` with `mov word [si+4], imm`, and two calls) and writes `Pd2Setup.inc`: what each
  writes, at 1993's places. `--check <Deluxe DREAMS1>` runs the same reader on Deluxe's program and compares it to the
  lists in `PdRules::setup`: every word agrees but the two that Deluxe is known to set differently (`8e8a` for
  Ignition, `9c22` for Beat Box). The reader therefore stands in for hand-reading the set-ups.
- Each PD2 table's set-up puts its objects at the same 1993 places as Ignition's, so the line-up is good: the pointers of
  table 0 are, word for word, Ignition's.

## What was found since (the rules are Deluxe's)

- A direct instruction diff of Deluxe's `PD.EXE` against `PD2.EXE` (numbers taken out) gives **34 hunks**, almost all
  the loader, the palette fades and the copy protection (`4b78`: a checksum of the BIOS and the disc). The rules' code is
  Deluxe's. So PD2's four tables run the existing handlers: what is new is **data**, and two things of the set-ups:
  the calls `4b54` (the lamps' unlit colours are the lit ones at half, 64 lamps' worth, done in `PdRules::setup`) and
  `4cd5` (a palette grey-scale when `9aa9` is 1: display only).
- **Homes.** What the line-up cannot place (PD2's lists are of other lengths) is put at `c000` and up (`HOME` in
  `re/genpd.py`; not `a000`: an address there reads as an arm flag, `8000 | 2872`), the words that lead to it or lie in it are
  `PD2_FIX` entries, and `negative()` and the list decoders in `PdRules.cpp` (`inHomes`) take `c000-cfff` for addresses. Stretches between two long ones at one shift take that shift (no length
  changed between them), and a short false match between them is dropped. Tests: `dreams2_lamp_lists_hold_together`
  (each table's lamp chains end, their records are records).
- **The referee** runs on `PD2.EXE` (`encore-oracle-dreams <DREAMS2> seeds frames <1..4>`; `re/genpd2dx.py` writes
  `tools/oracle/Pd2Dx.inc`, Deluxe against PD2, for its places by hand). `ORACLE_SETUP=1` lists what differs after the
  set-up, `ORACLE_WATCH=<1993 place>` says who wrote that place in `PD2.EXE`, and the homes (`a000-afff`) are compared too.
  Forced runs in `re/genpd2.py` (`extra_runs`, a fourth `True` overrides a false match) fixed the flippers' places, the
  list of shape heights (`80bf`, PD2 `8261`) and the sines' place (`80bb` is PD2's own `33b8` in its colours segment).
  Status (2 seeds of 400 frames, final build; see the table list below): all four tables with 0 seeds differing while the ball
  moves and in the rules. What it took: PD2 keeps objects in stretches of its data that have no place in 1993's layout
  (`fixed_copies` in `re/genpd2.py`: the lists at `0dbf`, the events at `16df`, `1703`, `2f5f`, `2f8d`, `2fbb`, `32f7`, `3325`,
  the lane objects `382b`, `3831`): they are copied whole to homes, with the words in them put at their places (flagged words
  of the `2a` lists, data addresses, the handler at `+16` as a code address); PD2's own handlers, which 1993 has no code for,
  are named `d000 + place - 3000` (`e150`, `e179`: Stall Turn's two ball locks, in `PdRules::handle`). Texts, and the
  dot-matrix pictures that are texts, are left alone (their letters are not addresses).
  Object lists that the line-up cut short (Stall Turn's `8992` and `8996`) are copied whole to homes by `repair_chains` in
  `re/genpd2.py` (its entries put back to 1993's places; the set-up word names the copy: `// LISTHOME` in `Pd2.inc`,
  `// ORIGINAL` in `Pd2Setup.inc`, so that regenerating twice gives the same files).

## What is left

1. Longer runs of all four (3 seeds of 1500 frames) and the flow (`ORACLE_FLOW`) against PD2.
2. **Sounds** (settled): `PD2.EXE`'s sound block holds the same jingle lists, main tunes (53, 47, 48, 57) and effect
   samples' order as 1993's, so `PD2_KEPT` (the demo's and the high-score tunes, the effects' period) is not a stand-in
   but what the program uses: the program reads no such lists (its code reads `3a6` jingles, `3ae` main tune, `3ba` the
   effect records), as Deluxe's (docs/dreams.md). The `LEVEL*.MOD` files are its own songs.
3. (done) **The game and the menu**: `dreams2-gog` playable, `Library::dreams2`, a page of its own, best scores for
   tables 9 to 12, recordings for tables 4 to 7 of `DreamsRecording`, library and menu tests. No banners are drawn.
4. (done) Two kept bot recordings per table in `tests/recordings/dreams2` (`kept_dreams_2_recordings_play_again_exactly`; made with `ENCORE_WRITE_DREAMS2=<folder>`).
5. **HD pictures** for the four tables (a roadmap item of their own; Pinball Mania's later).
6. Making Deluxe, not 1993, the engine's base layout: a refactor of every address in `PdRules`/`PdPhysics`/tests; not
   needed for Dreams 2 (PD2's lists differ in length from both), so not before it plays.

How the tables were told apart: `TABLE2M.*` are 320 by 512 pictures as Dreams' are; drawn in grey they read MNG
Revenge of the Robot Warriors, SFR Safari, STT Stall Turn, UND Neptune. Which table number is which comes from `PD2.EXE` itself:
its high-score lists run NPT, SFR, RRW, STT, each table's palette is the one at the set-up's `91bf` (`1eb8`, `2278`, `2638`,
`29f8`), and the original's menu shows them as F5 Neptune, F6 Safari, F7 Revenge, F8 Stall Turn. (An earlier guess, Revenge,
Safari, Stall Turn, Neptune, paired each table with another's picture, maps and colours.) The colours are the 256 of the
table's palette block, used as they are (1993's keeps 64 and copies them for what stands over the ball; Dreams 2's has its
own for all 256); the lamps' unlit colours are entries 64 on, and their lit colours are from entry 256 of the block, `0x240`
bytes past the unlit ones (the words at `8e98` and `8e9a`). Checked against the original running in DOSBox (Stall Turn).
