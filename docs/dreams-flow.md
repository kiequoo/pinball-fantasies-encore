# Pinball Dreams' game flow, from the GOG release (notes for the native engine)

The Dreams tables run today on Party Land's engine (`DreamsTable : PartyLand`), so they cannot start
without Pinball Fantasies' files. The plan is a game flow of their own (`DreamsGame`), written from
the GOG release's `PD.EXE` (Pinball Dreams Deluxe, `DREAMS1/`), with 1993's translated into its layout.
This page keeps what was found on the way.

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
data it works on is `PdDeluxe.inc`'s layout (`08bd` against 1993's `0a59`).

## To do

The flow's state machine (attract, new game, serve, play, drain, bonus, next player, game over, name entry,
tilt, pause, quit) is yet to be written down here with Deluxe's addresses, and then ported.
