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
    `libcapsimage.so.5.1`; copy it as `libcapsimage.so` on `LD_LIBRARY_PATH`.
  - `disk-analyse`: **build it with `make caps=y`**, or it cannot read IPF at all ("Failed to probe
    input file"). Run it with `-c disk-analyse/formats -f "Pinball Dreams"` (or `"Pinball Fantasies AGA"`).
  - `amitools` (pip) for `xdftool <adf> unpack <dir>`; `capstone` (pip) has an m68k disassembler.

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
