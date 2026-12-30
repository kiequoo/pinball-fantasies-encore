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

Not Fantasies' engine and not a 16-bit program like PD.EXE: a 32-bit protected-mode game inside a protected, packed executable.

| Part | Where | What |
|---|---|---|
| MZ header | 0 to 0x940 (148 paragraphs) | holds the program's splash text as ANSI codes ("PROUDLY PRESENTS PINBALL ... Pinball Illusions PC, (c) 1995 Digital Illusions CE, Licensed to 21st Century Entertainment ltd.") and the strings `illusion.386` and `cdadd.000`. A `SN94` mark follows the MZ fields at 0x1c |
| DOS stub | 0x940 to 0x5c50 (the MZ size, 23,632 bytes) | the code, entry at CS:IP 001c:0000 (file offset 0xb00). It is **not valid code as it stands**: disassembled it is nonsense, so the loader is scrambled and unpacks itself as it runs. The header asks for 16 KB minimum memory, no relocations |
| Overlay | 0x5c50 to the end (about 49 MB) | begins with a table of records and goes on to a second MZ (at 0x7f2b) whose bytes after the `MZ` are random-looking, i.e. encrypted or compressed. There is no sign of the usual extenders' marks (no `DOS/4G`, `PMODE/W`, `BW`, `LE`/`LX` header at a clean place) |

The records at the start of the overlay (`7d 00 ff 0e` first: 0x7d is 125) each have an 8-byte mark that is the same in all of
them (`1a 42 7a 7a 9a 2a 92 e2`), a string whose letters are scrambled the same way as the mark (every byte is of the form
`xxxxa` or `xxxx2`: probably a bit-reversal and a key), a zero, and three little-endian 32-bit numbers. Their sizes (several
hundred bytes to hundreds of kilobytes) and the `0x5c3a` that is in many of them, just short of the stub's size, suggest a
directory of the files packed after it: name, size, offset or packed size. Not decoded yet.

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

1. Run the stub in the oracle's real-mode machine (`tools/oracle`), up to where it starts the extender, and dump what it has
   unpacked: the decrypted loader, and the code that reads the overlay's table.
2. From that, decode the records' names and sizes and write the directory down here; take the files out.
3. Say which of the files are the tables' pictures, maps and music, in the formats of `docs/file-formats.md` where they match.
4. Draw one table's picture in the viewer, which says whether the port is realistic.

Each of these ends in this page: what was found, and how to check it.
