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

## The resource library (decoded)

The overlay is a library of 125 files, and its directory is read (`tools/illusions/library.py list <ILLUSION.EXE>` prints it):

- It begins with two words: 125 files, and the header's length (3,839 bytes). The header follows: a record for each file, in the
  order the files are stored: the name (with its path), **each byte rotated left by 3** (the stub's lookup rotates them back,
  `ror ah,3`, and compares with the name asked for after folding it to capitals), ended by a zero, and three 32-bit numbers: where the
  file is (from the library's start), its size unpacked, and the length of its packed stream.
- Each file is a 32-bit size (the unpacked size again) and then the stream, so the next file is 4 bytes on from the last stream's
  end. The last ends 4 bytes before the end of `ILLUSION.EXE`.
- The streams are packed with the stub's NLZW. Their first byte is 0 or 1 (probably the method; a file of 8 bytes has it 1) and some
  packed files are longer than they were (the method is not always a gain).

What is in it:

| Files | What they probably are |
|---|---|
| `DATA\S001` to `DATA\S004` | the four tables, each with: `STAGE.M` (230,400 bytes: a 320 by 720 picture) and `STAGE.C` (768: its palette), `ANIMS\ALLANIMS.MGL` and `MASKS\*.MGL` (sprite libraries: animations, lamps, drops, masks), `LINK1/2`, `MASK1/2`, `PIXELS1/2`, `HIDE1/2.M` and `ANGLE1/2` (the playfield's maps and the ball's angles, two layers each), `MUSIC.MOD` and `MUSIC2.MOD` (the music), `SPECIAL\VM_DATA.MGL`, and a big `FILE3` to `FILE6.DAT` |
| `SOURCE\T001` to `T004` `.BPC` and `.REL` | the tables' programs (`.BPC` is 70 to 125 KB unpacked; `.REL` 6 to 7 KB: probably their relocations) |
| `DATA\MISC` | fonts (`FONT*.M`), `FLIPDAT1.M` (155,136 bytes: the flippers' pictures) and `FILE2.DAT` (stored twice) |
| `CHOOSER\`, `INTRO\` | the table chooser (`.RIX` pictures, `INFODATA.MGL`, `MOD.MUS`) and the intro (`INTROANI.ROY`, `INTROPIX.MGL`, `MOD.INT`, `.FLD`, `SCROLL.DLT`) |
| `*.SDR`, `SETSOUND\SETSOUND.DAT` | the sound drivers by card (NOSOUND, INTERNAL, SBLASTER, SB20, SBPRO, SB16, GUS, PAS16, ADLIB, SM2, SNDSCAPE, THING): the same `.SDR` as Pinball Fantasies has, which says the two games' sound is one design |
| `ILLUSION.386` | the main program (288,028 bytes unpacked, 169,168 packed) |

## The NLZW packing (decoded)

`tools/illusions/nlzw.py` unpacks it, from the stub's own routine (0x378a to 0x38c6 of the unscrambled stub, with the coder at 0x34ed,
0x3475 and 0x3552). It is an LZW over a dictionary of 256 one-byte strings, whose **codes are written with an arithmetic coder**:

- The coder is the textbook 32-bit one (low, high and code registers; the range is scaled with `mul` and `div`; bits are shifted in
  as the leading bits of low and high agree, and the "close to a half" case takes off as many bits as it can at once, with the top
  bits of the three registers turned over). The stream's bits are read in 16-bit words, big end first, and the first 32 bits are
  the code at the start. The 4 bytes before a packed stream (the unpacked size) are not part of it.
- Every code is as likely as any other, so a code is just the scaled count: the range is divided into as many parts as there are
  codes the dictionary could have, which is its size plus one (the plus one is the string that repeats its own first byte).
- The first code of a block is a plain byte (the dictionary is empty, the total 256). After each code the total grows by one and
  a string (the last code's string and the first byte of this one) is added. When the dictionary has 7,999 strings it is made again
  and the next code is a plain byte; the coder's state is kept.

How it is known to be right: it uses every file's stream to within 3 bytes of the packed length for all the 80 files tried (the
smaller ones, up to 59 KB packed; a decode that parted from the program's would not come to the end together with the stream), the
5 bytes of `S003\SPECIAL\VM_DATA.MGL` come out as the text `EMPTY`, `CHOOSER\TUBE.RIX` begins `RIX3` (ColoRIX, a known picture
format) and `CHOOSER\MOD.MUS` begins with a module's title. `library.py extract <ILLUSION.EXE> <folder>` unpacks the whole library. All 125 files unpack with no error (about ten minutes in Python:
the bit reader is the slow part, and a C++ one will be needed in the app). `ILLUSION.386` unpacked begins with its own memory
messages ("... has failed to load due to a lack of free memory. You need ... 3,0 Mb").

## What this means for the port

1. The data is out. What is left is to know what each file is. Not all of it is a known format: `.RIX` is ColoRIX; `.MUS`, `.MOD`
   are modules; `.SDR` are the sound drivers (Fantasies has the same); `.MGL`, `.M`, `.BPC`, `.REL`, `.DAT` are the game's own.
2. **The music is already playable**: each table's `MUSIC.MOD` and `MUSIC2.MOD` are standard ProTracker modules (`M.K.` at byte
   1080, titles `music` and `law&just_jingels2`), which the module player Dreams' `LEVEL*.MOD` use reads as they are.
3. **A table's picture is read** (`tools/illusions/stage.py` draws all four): `DATA\S00n\STAGE.M` is an Amiga bitmap, **384 dots
   across and 600 rows, 8 bitplanes**, each row's planes one after another (48 bytes a plane), the first plane the lowest bit of a
   dot's colour and the high bit of a byte the leftmost dot; `STAGE.C` is the palette, 256 colours of 3 bytes (8-bit: the first
   colours' components are steps of 16, 4-bit colours as an Amiga's). The tables are, in order, City Jail ("Law 'n' Justice"),
   Babewatch, Extreme Sports and Vikings ("The Tales"). It was found by looking at the file as 1 bit a dot at several row widths
   (48 bytes gave shapes) and then trying 8 planes: a plane at a time gave noise, a row at a time gave the table. (A game made from
   the Amiga's would have its bitmaps so; the PC game does not turn them to chunky dots on disk.)
   The other `.M` files (`HIDE1/2.M`, `FONT*.M`, `FLIPDAT1.M`) are probably the same kind of bitmap (1 bit a dot: masks, fonts).
4. The program is compiled 32-bit code (`ILLUSION.386`, 288,028 bytes unpacked). Dreams' referee runs the real PD.EXE in a small
   16-bit real-mode machine (`tools/oracle`); this one would need a protected-mode machine. The port should not wait for it: the
   data can be read before the code is.
5. **It is a third engine, not Fantasies'**: a table's program, `SOURCE\T001.BPC`, is **relocatable native 386 code**, not
   bytecode like Party Land's. It begins with a table of 32-bit offsets (some with the top bits set), names the data files it loads
   (`data\s001\link1`, `pixels1`, `link2`, `pixels2`, `mask1`, `mask2`, `hide1.m`, `hide2.m`, `stage.m`, `stage.c`, `angle1`,
   `angle2`) and holds the table's texts ("COMBOS", "BONUS", "TOTAL BONUS", "NO BONUS", "PINBALL ILLUSIONS") and compiled code
   (`push eax/ecx/esi/edi` prologues). `T001.REL` is a list of dword offsets (0, 4, 8, ...): its relocations. So a table's rules
   are machine code to be disassembled or run, as PD.EXE's are, but 32-bit, and written for another game's loader
   (`ILLUSION.386`).

## The layers (read)

`tools/illusions/masks.py` draws them. `HIDE1.M`, `HIDE2.M` and `MASK2` are each **336 dots by 600 rows, 1 bit a dot** (42 bytes a
row, 25,200 bytes, high bit leftmost), the table's area at 7/8 of the picture's width. On City Jail `HIDE1.M` is the table's solid
silhouette (the board, with the lanes and ramps cut out), and `HIDE2.M` and `MASK2` are the ramps and the habitrail lane with their
walls, the mask drawn as outlines: so they are the layers the ball is hidden by while it is on a ramp, and the collision shapes.
`MASK1` (34,416 bytes) is not that size and is not drawn yet. `ANGLE1/2` are 3,150 bytes = 42 by 75, the same area in cells of 8 dots,
so probably a coarse map of surface angles; `LINK1/2` (4,800) and `PIXELS1/2` (42,930 and 22,780; `PIXELS` is pairs of bytes such as
`0a 0d 0b 0d 0c 0d`: tried as (x, y) points, and as 16-bit offsets into a 336-wide layer, and neither draws anything; the second byte is
small and repeats, 13 in a quarter of them, and `LINK2` is 600 rows of 4 words that are mostly multiples of 256, so likely an index
into `PIXELS` by row) are not understood yet.

## Next steps, in order

1. `MASK1`, `LINK`, `PIXELS` and `ANGLE`: sizes and shapes above; read them against the layers drawn (a list of points over the
   picture shows what they follow), and the sprite libraries (`ALLANIMS.MGL`, `LIGHTS.MGL`, `DROPS.MGL`: the lamps and animations)
   and `FLIPDAT1.M` (the flippers).
2. `T001.BPC` (73,728 bytes) starts with a table of about 45 dwords whose top two bits are flags (`c0`, `80`, or none) and whose low 30
   bits are offsets inside the file; the first ones point at the file names it asks for (`data\s001\link1` at 0x149, `pixels1`
   0x159, `link2` 0x16b, `pixels2` 0x17b, `mask1` 0x18d, `mask2` 0x4e5, `hide1.m` 0x83d, `hide2.m` 0x84f, `stage.m` 0x861,
   `stage.c` 0x2673), so a name is followed by space the loader fills (mask1's is 856 bytes, stage.m's about 6 KB). `T001.REL`
   has 1,707 dword offsets (4 bytes apart at first, then spread to 72,843), the places where the code is to be relocated. Next:
   the offsets after the file names, and the code at them.
   `ILLUSION.386` has a header of a few dwords (0x46480 twice: sizes of the parts) and then flat 32-bit code at 0x00 (`ndisasm -b 32`
   reads it). The first routine prints a hex string through **`int 0xfd` with `ah=3` and the character in `bl`**: the program calls
   its own services (as a pMAX program calls the extender) by software interrupt. A raw count of `cd xx` bytes is not to be trusted
   (data also has them); which interrupts are used and with what functions needs a proper disassembly pass first.
   Then take apart `ILLUSION.386` and the `.BPC` files: what the loader gives a table (its calls), what a table gives it (the offsets at
   the start of `.BPC`), and so what a table's rules ask of the engine. `ILLUSION.386` unpacked is a flat 32-bit program; its
   strings name the files it loads.
3. Show one table in the viewer (a page of its own in the menu, as Dreams has), with its music from the modules: playing nothing,
   but there.
4. Decide how the rules are to be had: a 32-bit machine to run the `.BPC` code, or the rules written again from it, as Dreams'.

Each of these ends in this page: what was found, and how to check it.
