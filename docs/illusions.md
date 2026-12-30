# Pinball Illusions

The survey for the roadmap item "Support for Pinball Illusions": what the files are, and what was found about how the program is
made. Nothing of Illusions is ported yet. Like `dreams.md` it is to grow into the page of what is known and what is ported, table
by table.

## The release

Pinball Illusions (Digital Illusions CE, 21st Century Entertainment, 1995). The only release at hand is GOG's (`game.gog`, a
CD image in raw 2352-byte sectors, MODE2; the data of each sector is 2048 bytes from byte 24, which turns it into an ISO that
7-Zip opens). `src/data/Releases.cpp` knows it ("illusions-gog", ILLUSION.EXE 49,171,271 bytes, sha256 `11a1494c...`) but only as
*recognised*: it is not imported or played.

The image holds two files, both dated August 1995: `ILLUSION.EXE` (49 MB) and `INSTALL.EXE` (59 KB). GOG's launcher runs
`ILLUSION.EXE C:\ILLUSION.CFG` from the mounted image (`ILLUSION.BAT`); the config is the only other file, and there is a `MUSIC`
folder of CD audio tracks.

## What `ILLUSION.EXE` is

Not Fantasies' engine and not a 16-bit program like PD.EXE: a 32-bit protected-mode game, started by **pMAX ver 1.30, a DOS
extender by FrontLine Design** (the stub's own banner: "Assembling date: 95/08/15", "Syntax: PM [Filename]"). FrontLine Design
is also who made the PC version of Illusions: it is described as a conversion of the Amiga's AGA-only game (see
[this listing](https://forceforgood.co.uk/action/pinball-illusions/)), which is a lead for "Find out whether Amiga Dreams and
Amiga Fantasies are the same engine" and its Illusions counterpart.

| Part | Where | What |
|---|---|---|
| MZ header | 0 to 0x940 (148 paragraphs) | the splash text as ANSI codes ("PROUDLY PRESENTS PINBALL ... Pinball Illusions PC, (c) 1995 Digital Illusions CE, Licensed to 21st Century Entertainment ltd.") and the strings `illusion.386` and `cdadd.000`. A `SN94` mark follows the MZ fields at 0x1c |
| pMAX stub | 0x940 to 0x5c50 (the MZ size, 23,632 bytes) | the extender, entry at CS:IP 001c:0000 (file offset 0xb00). **Scrambled on disk**: it unscrambles itself in the first 694,000 instructions (a loop), after which its code and strings are plain |
| Overlay | 0x5c50 to the end (about 49 MB) | begins with a table of records and goes on to a second MZ (at 0x7f2b) whose bytes after the `MZ` are random-looking |

Read from the stub once it has unscrambled itself (`tools/illusions/unpack-stub.cpp` runs it that far, in the oracle's CPU):

- It looks for a memory manager and reports "XMS detected", "VCPI detected" or "DPMI detected" (and refuses a DPMI server that is not
  32-bit, and warns about Windows), so it runs under any of them; its DPMI path uses `int 31h` (allocate descriptors and memory,
  set interrupt vectors and exception handlers, simulate real-mode interrupts).
- Its debugger strings give the pieces of a program it knows: "Main Program", ".386-File", "Descriptor List"; and "FATAL ERROR:
  Main Program Not Found" when the main program (`illusion.386`) cannot be found.
- It has a **resource library**: the strings "Resource library header", "Temporary decruncher dictionary" and "NLZW dictionary
  table" say that what is packed after it is compressed with an LZW variant (NLZW), and it names `SOUND.CFG` and `RESERVED.CFG`.
  So the overlay's table of records is most likely that library's header, with the files (the program, the tables' data) packed
  behind it.

The records at the start of the overlay (`7d 00 ff 0e` first: 0x7d is 125) each have an 8-byte mark that is the same in all of
them (`1a 42 7a 7a 9a 2a 92 e2`), a string whose letters are scrambled the same way as the mark, a zero, and three little-endian
32-bit numbers; one of them (`0x5c3a`) is in many records, just short of the stub's size. Probably the names, sizes and offsets of
the library's files. Not decoded: the code that reads them is in the stub, near the "Resource library header" string (0x2a48 of the
unscrambled stub) and the NLZW decruncher (0x33a7).

## What this means for the port

1. The data (pictures, maps, music, tables) is inside the 49 MB, packed with the program's own scheme, so the first work is to
   find the unpacking: either by reading it from the program or by running the program until it has unpacked itself.
2. The program is compiled 32-bit code. Dreams' referee runs the real PD.EXE in a small 16-bit real-mode machine
   (`tools/oracle`); this one would need a protected-mode machine and whatever the extender does. That is a large piece of work of
   its own, and the port should not wait for it: the data can be read before the code is.
3. It is likely a third engine; the first check, whether it is Fantasies' (Party Land's bytecode) or not, can be made once the
   data is out: Party Land's tables are bytecode in the program's data, which a pattern from `docs/engine-system.md` can be
   looked for in.

## Next steps, in order

1. Read the unscrambled stub (`ndisasm -b16` on the dump, from offset 0x10100) where it opens the overlay and reads the library
   header: it says how the names are scrambled and what the three numbers are. The 32-bit parts need a 32-bit disassembler
   (`ndisasm -b32`), and the stub's own 32-bit code is the NLZW decruncher.
2. Write the decoder (a short script first), list the files, and write the list down here.
3. Write the NLZW decruncher, and take the files out: `illusion.386` and the data.
4. Say which of the files are the tables' pictures, maps and music, in the formats of `docs/file-formats.md` where they match.
5. Draw one table's picture in the viewer, which says whether the port is realistic.

Each of these ends in this page: what was found, and how to check it.
