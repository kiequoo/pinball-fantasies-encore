# The Amiga version against this one

Working notes. This repo is built from the PC (DOS) game; this file records what the Amiga
Pinball Dreams does differently, so it can be added as a choice for the player.

## Getting at the Amiga game

- Source: IPF images of Pinball Dreams (Europe) (2 disks) and Pinball Fantasies (Europe) (AGA)
  (4 disks).
- IPF needs SPS's `libcapsimg` to read. `disk-analyse` (keirf/disk-utilities, built in a scratch
  directory, not kept here) turns an IPF into an ADF, with `-c .../formats -f "Pinball Dreams"`.
- First attempt: `disk-analyse` built, but "Failed to probe input file": no capsimg library yet.
- Next: build `libcapsimg` (FrodeSolheim/capsimg, the open build of SPS's IPF library) so
  `disk-analyse` can read the IPFs. The first attempt at fetching it was blocked and is waiting
  for approval.
