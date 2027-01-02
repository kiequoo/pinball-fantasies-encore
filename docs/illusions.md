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

## A table's program (`T001.BPC`)

73,728 bytes, relocatable (`T001.REL` has 1,707 dword offsets, 4 bytes apart at first, spread to 72,843). It starts with a table of
about 45 dwords whose top two bits are flags (`c0`, `80`, or none) and whose low 30 bits are offsets inside the file. The first ones
point at the file names it asks for (`data\s001\link1` at 0x149, `pixels1` 0x159, `link2` 0x16b, `pixels2` 0x17b, `mask1` 0x18d,
`mask2` 0x4e5, `hide1.m` 0x83d, `hide2.m` 0x84f, `stage.m` 0x861, `stage.c` 0x2673); a name is followed by space the loader fills
(mask1's is 856 bytes, stage.m's about 6 KB). Its code is not yet read (see the way below: the referee comes first).
`ILLUSION.386` prints a hex string with `int 0fdh`, `ah=3`, the character in `bl`.

## What the program is, and how it is loaded (read from the stub)

The stub is **pMAX**, and `int 92h`, `93h` and `94h` are **pMAX's own services**: the stub calls them itself (`ah=1` of 94h loads
the "Main Program" file from the library, 92h's `ah=1`, `6` and `8` get memory and segments), and `ILLUSION.386` calls them too (88,
64 and 54 times). `int 31h` (DPMI) is what the stub uses when pMAX is running under DPMI instead; `int 0fdh` `ah=3` prints a character.
So there are two things to put in place of the extender: its services, and the protected-mode processor.

`ILLUSION.386` (pMAX's ".386-file") is laid out, from the stub's loader (stub 0x1310 to 0x1555):

| at | what |
|---|---|
| 0x00 | dword 0: where the first segment begins in the loaded block |
| 0x04 | dword: that segment's size, 0x46480 |
| 0x08 | byte 1; byte 9: the number of further segments (2) |
| 0x0a | dword: the bytes of image to load, 0x46480 |
| 0x0e | dwords 0x2a3 and 0x18: not yet read (start address? stack?) |
| 0x14 | the segment table: 8 bytes each, (offset, size): (0, 0x46480) and (0x46480, 0) |
| 0x24 | the image (0x46480 bytes), then 156 bytes: 5-byte records (a dword and a byte) that start `a5 02 00 00 00`, `91 61 00 00 00` |

Segment 0 is made a 32-bit code segment (access 0x9a, 0x40 in its flags) and the rest data segments (access 0x92). The program is
therefore **segmented 386 code** with far calls and selectors (`ljmp`, `retf`, `lds`, `arpl` are in it), not a flat program, so the
referee's processor must have descriptors, 16-bit and 32-bit segments and a selector for each.

The code is also hard to read as a straight listing (a straight sweep gives 111,966 "instructions" of which most are data: runs of
`add [eax],al`). Fantasies and Dreams were read by the way `docs/own-engine.md` says: run the program in a referee, mark every
address an instruction was run at, and disassemble from those and from the jumps and calls they lead to (`re/disasm.py`). That
is the way here too, so **the first thing to build is the referee for this engine**.

## The referee, so far (`tools/oracle`, as for the other two games)

It is built the way the Fantasies and Dreams referees are (`docs/own-engine.md`): a target of the build, `encore-oracle-illusions
<game folder>`, that takes the game's own folder (the one with `ILLUSION.EXE`) and reads the library itself
(`src/data/PmaxLibrary`, with the NLZW unpacker in C++: all 125 files in about a second, tested in
`tests/engine/test_illusions_library.cpp` with `ENCORE_ILLUSIONS`, and skipped without it). The machine, `IllusionsMachine`, takes the
options the original asks its own set-up utility for from a `Config` of ours (the sound driver; the app's options screen will fill it
in), and never runs that utility.

`Cpu32` is a 386 for segmented protected-mode programs (selectors are the machine's own table; all the integer instructions, no
x87 or system instructions yet: an unknown opcode throws, naming where). Unit tests in `tests/test_cpu32.cpp`; it was also checked
against Unicorn on about 14,000 random instructions (`tools/oracle/test/cpu32-diff.py`; the only differences left are flags the
manual calls undefined). The machine loads `ILLUSION.386` as the stub does (code selector, the two data selectors, the 24 selector
relocations), starts it at its entry (0x2a3) and logs every service it cannot answer yet. What the services are, as found from the
stub's own use of them and from the program's callers (`int 92h` memory and segments, `93h` the program's environment and
selectors, `94h` the library):

| call | does | done |
|---|---|---|
| 92:0b | four memory figures that must add up to over 3.1 MB (the program refuses to run otherwise) | yes |
| 92:01, 06 | a block of ebx bytes, named by esi: its linear address in eax | yes |
| 92:04, 07, 0a | the same, but with a selector of its own, returned in eax | yes |
| 92:02, 05 | free a block / a segment | no-ops |
| 92:08 | holds or releases interrupts (bl) | no-op |
| 93:11 | the command line: selector in eax, offset in edx, text ending in 0 | yes (empty) |
| 93:15 | a two-letter id the program branches on (`VS`, `GR`, `GS`: not yet known what of) | `VS` |
| 93:03, 04, 09 | the handler of a hardware interrupt (bl = the IRQ): get, set, unmask | yes (IRQ 0 and 1 are delivered) |
| 93:05, 06, 07 | selectors over the video memory (A0000) and the text screens | yes |
| 93:08 | a new selector for the segment in bx with the access rights in dx (0x409a: 32-bit code): a loaded driver or table made callable | yes |
| 93:0b | the linear address a selector starts at | yes |
| 93:0c | a flat selector over all memory | yes |
| 93:13 | the real-mode transfer buffer (selector in eax, segment in bx) for BIOS and DOS calls | yes |
| 93:14 | changes a segment's access rights in place: the game builds code at run time and makes it executable | yes |
| 94:01 | loads a library file (named at ds:edx; esi says what it is for) whole into a segment of its own: its selector in ax, carry if missing (41 uses) | yes |
| 94:05 | writes the sound driver's file name at ds:edx, as the sound set-up would have saved it | yes, from our `Config` |
| 94:07, 08 | the program's own file name, from the command line | stub: ok |
| 94:03, 04, 06 | load a sound driver by its 4-letter id, write the config, read | not needed so far |

Also answered: BIOS video (`int 10h`: mode set; the VESA probe fails so the game stays on VGA), the keyboard (port 60h and IRQ 1),
MSCDEX (one CD drive; its requests are answered "done": the original played its music as CD audio), and `int 21h` print and exit.

**The sound driver.** The game loads the driver (`NOSOUND.SDR`, a 32-bit pMAX program too), makes it code with 93:08 and calls it
through a far pointer: function 0 initialises it, handing it a table of the game's own wrappers around the pMAX services (so the
driver allocates memory through the game). Function 0x0e registers the game's per-frame callback (`4C85`, which adds one to the
frame counter the game waits on) and another that sets the screen's start address. The driver's timer interrupt (IRQ 0) calls them:
it first **measures the video frame against the timer** (it syncs to the retrace, latches the counter at several points, with
the status port's bits 0 and 3 and the timer's latch) and then programs the timer to fall at chosen scanlines. So the referee has
one timeline: time is counted in timer ticks from the instructions run (30 million a second, so a run is the same each time),
the timer counts down from it (with latch, reload and the modes the driver uses), and port 3DA's retrace and blanking bits
come from the same time (70 Hz, 449 lines, 400 shown).

**Status.** `encore-oracle-illusions <game folder> [instructions] [--keys <frame>:<scancode>,...] [--png <file>]` runs the intro:
the Pinball Dreams logo and the credits ("Pinball Illusions, Concept & Design, Digital Illusions") are drawn by the original's own
code. The planar 16-colour mode (`0Dh`) the chooser uses has a renderer; the 256-colour unchained mode's still needs its row doubling
sorted out (the picture comes out twice). Past the intro (Esc), then the credits (Space), the game loads the first table's program (`T001.BPC` and its relocation table, which it patches itself) and **draws the table: the playfield with the dot-matrix display** (about 8.8 billion instructions). Later in the run the original's own code drew every pixel. Not yet: the chooser, the ball, the flippers (keys), sound.

Lessons from getting there: a pMAX program addresses everything it loads as the block's linear address minus its own base, so its code and data segments reach all memory; `94:01` returns the size in `edx`; `93:08` with access 0 is a plain alias; an IRQ nobody set must answer with a harmless handler (the driver restores what it read); the driver's timer interrupt measures the frame against the retrace, so one timeline serves the timer, the retrace and the keys.

## The way to playing it

1. **Referee** (`tools/illusions/`, a new machine as `tools/oracle` is for the 16-bit games): a 386 with selectors and 16/32-bit
   segments, the x87 instructions the code uses, memory, pMAX's services (92h, 93h, 94h; 31h for what the stub asks of DPMI),
   DOS and BIOS calls (21h, 10h, 16h), the video card (the game sets its own mode; VESA calls will show), the keyboard, the timer,
   and the silent sound driver (`NOSOUND.SDR`, in the library). Coverage as in `docs/own-engine.md`.
2. **Read the engine** from that: disassemble from the covered addresses, name the pMAX services and the engine's own entry points,
   and see what a table (`T00n.BPC`) is given and gives (`int` services? a call table?).
3. **A table running in the referee**, drawn and played with keys: the first time it can be played, and the reference all later
   work is checked against.
4. **Decide the shape of the port.** Either rewrite the engine and the rules by hand as C++ (as Dreams and Fantasies are, written
   from the listing and checked against the referee frame by frame), or let the app run the original machine code in a processor
   of its own. The rule in `docs/own-engine.md` is the first: the referee is never part of the game. The engine is 288 KB of code
   and a table's rules 70 to 100 KB each, so this is the largest piece of work of the project; the data side (pictures, layers,
   music, the other tables' files) can go into the app long before it.

## Next steps, in order

1. More of the referee: past the intro to the chooser and a table (the keys the intro waits for), the 256-colour picture's row
   doubling, then x87 where the code uses it. After that, disassembly from the covered addresses (`re/disasm.py`'s way).
2. Then 2 to 4 above.
3. In parallel, what does not wait for the code: the sprite libraries (`ALLANIMS.MGL`, `LIGHTS.MGL`, `DROPS.MGL`), the unread
   layer files (`MASK1`, `LINK`, `PIXELS`, `ANGLE`) and `FLIPDAT1.M`.

Each of these ends in this page: what was found, and how to check it.


## Playing in the referee

`ENCORE_FRAMES=<n>` runs to a video frame (70 a second; the table is up at frame 1206, 25 seconds for 1,500 frames) and
`--keys <frame>:<scancode>,...` presses keys (hex; bit 7 set is the key going up). Found by playing: **Esc** skips the first
screen, **Space** the credits (Space on a table is the table menu, Esc quits), **F1-F8 or Enter** "begins play" (a key has to be held for a
few dozen frames: the game polls a table of key states its keyboard handler fills, so a short tap is lost), **Enter** is
the plunger. The keyboard handler is the game's own (IRQ 1, port 60h): a key is down in a byte table at `d984`.

## The hosted player (retired)

Until the start-up was ours, `--illusions` (and `encore-illusions-play`) played the original's program itself in the referee's machine, as the reference to play against. Dreams and Fantasies have no such player, and with the start-up now native (below) the tables are ours end to end, so it is gone from the app: `--illusions-native [table] [folder]` opens a table on its own, the menu opens them as it does the others, and the machine (`tools/oracle`: `Cpu32`, `IllusionsMachine.h`, `encore-oracle-illusions`) stays only as the referee that routines are checked against. The rest of this section is kept as the history of how the original's program runs.

### How the original ran in the machine
`pinball-mirage-anthology --illusions [folder]` (or the small `encore-illusions-play <folder>`) plays the game: the original's program
run by the referee's machine (`src/game/IllusionsPlayer.cpp`, with `tools/oracle/Cpu32`, `Vga` and `IllusionsMachine.h`) in a window.
The folder has ILLUSION.EXE in it (the GOG one, extracted: `game.gog` is a disc image, 7z reads it); by default `ILLUSIONS` beside `DREAMS`.
This is **not our engine**: the game's own code does the tables, the physics, the sound mixing and the display, so all four tables play
exactly as the original does. It is the other road the project allowed for (docs/own-engine.md describes the one that rewrites a game;
for Illusions that is 288 KB of engine and 70-100 KB of rules a table, so this one comes first).

- **Keys** are the PC's: F1-F8 or Enter begins play, Left and Right Shift are the flippers (Left Ctrl too), Enter plunges, Space is the
  table menu, P pauses, Esc quits. They go to the game's own keyboard handler as scancodes.
- **Speed**: the machine runs 18 million instructions a second on the game's clock, which is the 70 frames a second of the original (it
  keeps that on a laptop of today; a slow computer drops frames, and the game goes slower).
- **Sound**: the library's SB20 driver, mixing in software, plays through a Sound Blaster 2.0 the machine has (DSP, DMA, mixer, IRQ 2;
  `SoundBlaster.h`); 8-bit mono at 16 kHz, as that driver does. `ENCORE_SOUND=NOSOUND` is silent, `SB16` and the other drivers are not
  supported by the card yet. The CD's own music (Red Book tracks the original played by MSCDEX) is not played.
- **Menu**: with an ILLUSIONS folder (ILLUSION.EXE in it) in the preferences folder, the app's menu lists PINBALL ILLUSIONS and its four tables. Choosing one ends the app's window and runs the original program on that table (the game's own table chooser is skipped; `Config::table`). Quitting the game quits the program.
- **Not done**: saving high scores to disk (the game asks the extender, which says it is done), a gamepad, our options
  screen (the CRT look, HD pictures), the fullscreen toggle, a pause when the window loses focus.
- A test, `illusions_machine_plays_the_first_table` (ENCORE_ILLUSIONS), runs the game to a table with a ball in play.

## The rewrite (started 2026-12-31)

The decision is to rewrite the game's rules and engine in C++ as for Fantasies and Dreams, with the hosted original (above) kept as
the reference to play against and to compare with, and as the way to play until the rewrite is done.

**Tools.** The referee writes, at the end of a run, the program's address space (`ENCORE_DUMPEND=file`; offset 0 is the image base,
the main program is 0 to 0x46480, the table's program `T00n.BPC` is at 0x822000) and every address it ran with a count
(`ENCORE_COVER=file`). `re/illusions/disasm.py <dump> <coverage> <from> <to> [out]` lists the code between two offsets, starting at
every address that ran and following direct calls and jumps (about 48,000 instructions in 418 routines for the main program; data
between routines is left out). Two runs of different length, subtracted, give the instructions each routine ran in the frames
between them.

**First findings (City Jail, 500 frames of play).**
- One frame is about 257,000 instructions, and 81 % of them are one routine, `0x29889`, which is the main loop's wait: it spins on
  the byte at `0xbad1`, which the timer interrupt sets. So the game logic itself is about 48,000 instructions a frame, spread over
  many small routines (the next ones: `0x29155`, `0x753`, `0x27d0a`, `0x28ea6`, `0x15ced`, `0x157ea`, `0x2ef7a`).
- The table's program has code too (`0x8220b6` is a routine that fills a list of records from the layer data); only 65 of its
  instructions ran in the 500 frames, so most of a table's own rules are reached only by events (targets, modes) not yet played.
- Order of work: (1) the frame loop `0x29889` and what it calls in order; (2) the ball's state and its step; (3) the layers' use
  (collision, angle); (4) flippers and their key handling; (5) the table's program; (6) the display lists (sprites over the
  playfield, dot matrix); (7) the sound calls. Each is checked by running the referee and our code on the same keys and comparing
  the ball's state a frame at a time, as for Dreams.

### Ported so far (checked against the original, 0 differences on all four tables)

`sumRuns`, `ballAgainstBitmap`, `ballBackToStart`, `objectTakesWorldSix`, `ballMeets`, `ballStep` (10540), `ballVelocity` (12c20), the trigger kinds 0, 1, 2, 3, 6, 12 and 15 (`triggerGate` 2c59c, `triggerTarget` 2c4b5, `triggerAreasB` 2c462, `triggerAreasAHeld` 2c40f, `triggerRelease` 2c3ed, `triggerResetModes` 2cedd, `triggerAreasA` 2c41a) and `eventNote` (2ecce), `keyLevels` (2b3be), `cameraFollow` (301c9, with 29813), `countdowns` (2cbcf), `touchedEvents` (2c7fc, with its kind 0 at 2c8c2: that kind ran once in a long run, its lamp branch is not confirmed), `animations` (2ef7a), `scriptRunner` (2d080; its step routines are still the original's), `lampLists` (2ed15), `timedBytes` (308e7), `pauseKeys` (2b4ec, idle case), `lampClear` (2e82f), `lampTimers` (2e8cd), `timedRecords` (2cb69), `movingRecords` (2eac9, idle case), `modes` (2cd3c, with the modes' scripts: running, waiting and ending; the call at 2cfc8 is not seen), `scoreAddOnce` (2fd11) and `scoreAddTwice` (2fbbf), the packed-decimal scoring, `eventQueue` (2fe8e), `eventAct` (3007a), `ballLaunch` (2f2af, the plunger), `ballTriggers` (2c1da, the trigger areas; the routines for the kinds are still the original's), `ballFrame` (1023e, the whole step loop), `ballFrameEmpty` (1048b), `cameraEdges` (104a5), `ballCamera` (144ad; the branches for the keys at +0xe7e and +0xefe have not run yet), `ballObjects` (133bf; two objects meeting, at 13597, is `objectsMeet`: eight ways by the sector of the touch, written from the listing and played in Babewatch's whole game, but the machine's referee run has not reached it, so it is not compared).
Routines of the original that ours still calls (for example the contact handlers) are run on the machine through `Space::call`.

To compare when the three games play natively (Phase 4 and after): the dot matrix (drawing and its options are likely shared; whether
Illusions' display text is made of characters as in the other two is not yet known), the pause menu, name entry, scores, replays.

With all of them in `ENCORE_REPLACE=all`, City Jail's picture at frame 2500 is identical to the original's (byte for byte), so the ball's
whole step now runs in C++ and the game plays on from there.

### Flippers and input (found)

- The keyboard's interrupt handler (`a076`) keeps a table of key states at `d984 + scancode` (0xff held) and a toggle at `da84 + scancode`
  (bit 7 of the index for the extended keys). The world's bytes `+0xe70`, `+0xe63`, `+0xe7c`, `+0xee3` that `ballCamera` reads are entries
  of that table: left shift (2a), left ctrl (1d), right shift (36), right ctrl (9d). So the native engine only has to write that table from
  the shell's keys; nothing of the handler needs porting.
- The flippers are the world's regions (list at `+0x28fe`, 0x1f7 bytes each): the angle words at `+0x10` and `+0x12` are moved a step a frame
  towards the held end or the rest by `ballCamera` (144ad), which is ported. The ball meets them through `ballMeets` like any other
  region. So the flippers' motion and their reaction on the ball are already C++.
- The frame loop of a table (`2b21e`): wait for the tick (29889), input and lamps (2b49a), the step loop (1023e), 2c1da (the regions'
  triggers, by a jump table at 2c3dd), 2f2af, 2fba8, then the score and dot matrix text (30368, 27783), 2758b, 2ed15, 2b3be. 14dd6, 26977 and
  269b0 only draw (sprites to the screen).

### Where the frame's work is (profile of 600 frames, City Jail)

A frame is about 254,000 instructions: 209,000 are the idle wait at `29889`; the rest is about 45,000. Of that:
- drawing (sprites and layers by `rep stos` and `lodsb` loops, `29155`, `27d0a`, `753` and friends) is the biggest part;
- the lamps and the animation lists (`28ea6`, `28ff8`, `28fba`, `2ef7a`) compare a state with the last one seen and draw what changed: display;
- the ball and the flippers (`1023e` and what it calls, `2c1da`, `2f2af`) are ported, and about 10% of a frame.

So the rules are not in a big loop of the main program. They sit in the handlers of the trigger areas (the jump table at `2c3dd`, about
40 entries, one per kind) and in the table programs. In 600 frames of City Jail only 5 of those handlers ever ran, so most of the rules are
unexercised; widening coverage (forcing the events) comes before porting them.

`ENCORE_TOUR=n` (referee): every n-th look at the trigger areas puts the first object into the next area of its list. On City Jail it
reaches the same 7 kinds of handler (0 1 2 3 6 12 15) as long flipper play does, so the other kinds of the jump table are probably not
used by that table (the table's words after the 16th entry already point into the code: it is not a table of 40 kinds).

### The tables' own code is small (coverage of the four tables, about 500 to 12,000 frames each)

Instructions run inside the table programs (`T00n.BPC`, loaded above the main program): City Jail 65, Babewatch 224, Extreme Sports 136,
Vikings 55 (the first of them are an `0x…b4` entry: a few setup routines). The main program runs about 31,000 distinct instructions.
So the rules are not code of the tables: they are data (areas, records, events, scripts of steps) that the main program interprets with
the routines ported so far (triggers, events, score, modes). What is left to port is that interpreter and the display, not four rule books.
That makes Phase 3 shorter than first guessed; the risk moves to widening coverage of the interpreter (modes, multiball, bonus, game flow).

Note on `ENCORE_TOUR`: it moves the ball, so a game run with it takes other paths (the lamp lists are not used). Check the trigger handlers with
it, the lamp and timer routines without it.

### Frame routines (Frame.cpp) and display (Display.cpp)

`Display.cpp` holds the drawing routines written again over the video card's planes (the lamp sprites 29155/29265/2909f/29033/28f41, the
moving things 28ea6 with their shapes in the ball's bitmap 2942c, the flippers 156c4 with 15c1a/1572d/157ea/15ced, the overlay 27d0a, the
dot-matrix text 27783 with its glyph routines and fonts); the referee compares the card's planes too (`Routine::video`). `Frame.cpp` has the
frame's order of work (2b76e, 2b49a, 2b4b9, 29889 less its wait), the balls lost (2c0c7) and the timed lists (30784). The ball's own drawing
(14dd6, 26977, 269b0, 2690e, 269d7 and the unrolled pictures at 36320 to 3c5a0) and the dot matrix's animations (27a0e, 27c2a) are still the
original's. With `ENCORE_REPLACE=all` the table plays its frames through `tableFrame` (a picture of City Jail at frame 2500 shows the table and
a score), which is the first time the table's frame is ours as a whole; the rarely run branches of these routines throw "never seen" until they
are read from the listing and checked.

### Playing with our routines in place

`encore-illusions-play` now sets `ENCORE_REPLACE=all` unless it is already set (`ENCORE_REPLACE=none` runs the original alone). In replace mode a
routine of ours that stops on a branch nobody has run (it throws "never seen") has its writes undone and the original's code runs in its place, and
the first time per routine a line says so on stderr. That makes replace mode safe to play, and it lists which branches still need reading.
`ENCORE_HOSTCALLS=1` prints, at the end, which routines of the original ours still calls and how many instructions they ran.
With all routines ours, a frame still runs about 12,000 instructions of the original: the sound driver's interrupt (most of it), the ball's picture
(`2690e`, `269d7` and the unrolled drawing at 36320) and the start-up and loading code, which has not been ported.

### The engine with no machine (`IllusionsEngine`)

`ENCORE_SNAPSHOT=<file> ENCORE_SNAPSHOT_AT=<frame>` makes the machine write its memory, the segments' bases and the video card to a file at the first call
of the table's frame routine from that frame on. `encore-illusions-native <snapshot> --frames n --keys frame:scancode,... --png file` loads it in
`IllusionsEngine` (src/engine/illusions) and plays it with our routines alone: the retrace's frame flag and scroll, the timer's count and the keyboard's
tables are done in `IllusionsEngine::frame()` and `::key()`; the original's routines that ours still calls are listed as "missing" at the end (they
do nothing). The ball's pictures are run by `PixelCode` (src/engine/illusions/PixelCode.cpp), a small interpreter of the few dozen instruction forms the
program's own shape code uses (it reads the code from the program's memory, so the shapes stay the player's own).

Where it stands (all four tables, from a snapshot): the table plays and is drawn, the dot matrix too. Ported since: the reset family (the objects, regions,
areas, lamps and the matrix at the start of a game and of a ball: `Reset.cpp`), the bumpers' kick, the script steps (the 32 of 2d18f), the sequences, what
a completed region does, the target and gate handlers, the matrix queue and its script commands, the lamp records and palette commands, the action stack,
and states 2 (a game begins), 5 (the next ball), 6 (ready to plunge) and 7 (the ball is gone). The tables' own code (`T00n.BPC`: the bonus screen and the
start of a ball, 80 to 250 instructions each) is run by `TableCode`, a runner of the 386 forms that code uses, reading it from the program's memory.
Long routines (`longRun`) keep no undo log, because the log of a loop that runs for thousands of frames ran the machine out of memory.
The sound requests go to `onSound`, and `SoundMixer` mixes the effects (signed bytes, mono, 16129 a second, the rate the original's driver set the card to;
pan and the second request kind of 9f88 are not used yet). The start-up is still the machine's: `--illusions-native <table>` boots the original's program
once, presses its start key and takes a snapshot in memory at the first call of state 6, and from there `IllusionsEngine` plays the table in the window at
70 frames a second. The game's end (state 3) and the others the shell owns (0, 9) make the engine report `over()` when it reaches them.

**The start screen and the game's end (2027-01-01).** A table opens on the original's start screen, as Pinball Dreams' and Fantasies' do, and waits for a game
(`IllusionsGame::waiting()`): `illusionsSnapshot(..., players = 0)` takes the snapshot there, and state 1 (`2a4f8`, `stateStartScreen`: the players' scores in
turn, then the four best scores, the table's own message once a round; a key at +0xe81.. sets the players and state 2) and state 8 (`2bb3e`, `stateAgain`: a ball
the player was awarded, played again on the same ball number, which the engine used to take for the game's end) are ours. A start key goes to the same table: F1 to F8 and 1 to 8 (the original's key table at +0xe81.. takes F1 to F8) begin a game of that many players, and Enter,
sent as the keypad's Enter (+0xee2, "one more player"), begins one of one; the original's own states 2 to 6 then run, so the view scrolls down to the ball and
the music goes on as it does in the original. While the first ball is waiting the same keys add players (`keyLevels`, 2b3be, up to eight). The plunger is
the Down arrow only (the original's Enter plunges): Enter is how Pinball Dreams and Fantasies add a player, and the pad's Y and A are the same on all three.
The game's keys are read once a frame from a table, so a release is held back until one frame has read its press (`IllusionsGame::send`), or a tap of a pad's
button would be lost. A recording is the first game from the start screen (`IllusionsRecording` format 4, `players` the players at the game's end). At the game's end (state 3) the shell settles the best scores and asks for the names as before (the
original's own entry, 2aff5 and below, is not ported: none of the recorded runs reached it), then `IllusionsEngine::backToStart()` does what `2af79` does after
them (the scores' round set going, the players cleared, state 1): the table stays on its start screen, and the menu is only reached by Escape, its question, and Y
(or the pause menu's LEAVE TABLE). `stateStartScreen` is checked against the original (`ENCORE_CHECK=stateStartScreen,scoreBest`, 943 calls, 0 differ but for
the keyboard's and the timer's own bytes, now left out of the comparison). The quit key (+0xe47) and the other key (+0xec5) of the start screen are the shell's
(it takes Escape first) and have never been seen in the original's run.
In the app (`src/game/IllusionsGame`, a `PlayableTable`): the menu's Illusions rows open the native table (`--table 9` to `12` from the command line), in the
app's own window, with its pause (Esc, P), sound card and rumble hooks. The table's start-up snapshot is made by the machine once and kept in
`<preferences>/cache/tableN.snap` (made from the player's own files, never shipped); while the menu is looked at the four are made in the background. The
picture is the card's own, 336 across, the dot matrix included (so `displayRows()` is 0 and the original's HD pictures are not used). The effects come from
`SoundMixer`, the music is the table's `MUSIC.MOD` looped by `MusicDriver`; the jingles are done (next paragraph), and the pan (the sample record's byte +4, 10 to 64 in a game) is not used: the driver the start-up picks is the Sound Blaster 2.0's, which is mono, so the original's own output has no pan either. The second request kind (9f88, driver call 7, two numbers) came once or never to six times in a 30,000-frame mashed game (City Jail: cl 3, ch 1; Extreme Sports: 1, 1), so it is a rare music command whose meaning is not read yet. `--illusions` still plays the
original program on the machine as the reference.
Open: options of the app other than the pause (HD pictures, the dot matrix's place), best scores and recordings for these tables, gamepad checks, the
Amiga's physics.

**The redrawn (HD) stage** (`IllusionsGame::drawHd`, `illusions::readStage`). The window is the stage picture (`STAGE.M`, 384 by 600) seen through the card:
the card's start address divided by 84 (a row of the unchained mode) less 64 is the stage row at the window's top, and a dot of the window that has the
colour the stage has at that place is a dot of the stage, so the renderer draws the replacement (`illusions_stage1.png` to `illusions_stage4.png`, the
whole 384 by 600 stage at any size) under it; the others (the flippers, the ball, the lamps and the parts that move, about 5 to 10 in a hundred) and the dot
display stay the original's. With no replacement picture the table is drawn as before and the HD option is left off for it.

*The lamps.* `STAGE.M` shows the lamps lit; the game draws each unlit lamp as a sprite over it (two tables of sprites, 283be with its list at 28c19, swept
by 29033, and 285bd with the list at 28c25, swept by 28f41). `illusions::lampPictures` (`LampPictures.cpp`) runs the table from its snapshot for 90 frames on
a private engine, sets every lamp's byte off and then on, runs the sweeps, and reads the card's stage each time: the dots that differ are the lamps (about
7,500 to 9,800 a table). A window dot that is the "on" dot is marked fully lit (the picture's top bits, `HdFrame::kLitShift`), one that is the "off" dot
unlit, and the renderer blends the lit and unlit pictures by that, as for the other games' playfields (`IllusionsOn1..4` is the lit partner of `Illusions1..4`).
The redrawn stage as it comes out of the art process is the lit picture (`illusions_stageN_on.png`); the unlit one (`illusions_stageN.png`, the one drawn)
is made from it by `tools/lamps.py` of the art workspace, which tints each lamp dot by the ratio of its unlit to its lit colour over a soft mask. A lamp
that the table's own code draws (Babewatch's fish "Surf's up" is one: dark, it is not in either sweep) is not in the mask: lit, its dots are the stage's
and are redrawn; unlit they are the original's dots. What a flipper or the ball covers is judged by the clean picture under them (selector `a119`, laid out
as the cover picture; the one the program puts back when it erases them): only the dots that differ from it are theirs, and they become what the clean
picture has there, so a flipper over the fish leaves the fish's dark dots alone.

*The flippers and the ball* (`IllusionsGame::drawHdSprites`). The flippers are the four records of the world (`W+0x28fe`, `0x1f7` bytes each, kind 3 unused;
+2 x and +4 y the hinge, +6 the base angle, +0x1a the turn); the picture of a flipper is (base + turn) modulo 120, three degrees to a picture, clockwise,
and the rests are picture 9 for the left ones and 50 for the right (a base angle past 30 is a right one). The bat is the same on every table (`FLIPDAT1.M`),
so two pictures do (`illusions_flipper_left.png`, `illusions_flipper_right.png`: the bat's 64 by 64 dot rectangle at 3x, the hinge at (8, 8) or (41, 8) of
it), turned about the hinge by the renderer's flipper shader by the picture's distance from its rest. The ball is an object of the list at `W+0x1046`
(count at `W+0xd32`, x at +0x12 and y at +0x14, about 16 dots across); `ball.png` is the one of the other games. What the original drew of either (the
window's dots that are not the stage's in the flipper's 64 by 64 or the ball's 20 by 20) is mapped to the stage again, and the cover picture (what hides the
ball: ramps, rails; selector `a11b`) is kept as a 336 by 600 mask, less the ball's own marks at the start, to hide the picture of the ball.

The four pictures (`assets/hd/illusions_stage1.png` to `4`, 1152 by 1800: the stage three times over) were made as Dreams' were (`dreams.md`, "Making
the HD pictures"): the stage in four overlapping tiles of 192 rows (32 shared), each shown at 3x and redrawn by the Gemini app in a new chat, each result
checked against the original (colour error, edge fit and drift, `check.py`) and the tiles blended across the shared rows. Two things particular to these:
the window shows only the stage's first 336 of its 384 columns (the rest is black, and a piece with black in it needs "areas that are plain black stay
plain black, and nothing is added outside the table" added to the prompt, or the model draws into them), and the stage already has some lamps drawn lit
in it, which come out as they are (lit: the stage pictures are the lit ones, see below). The bumpers' and slings' animations are drawn by the game over the stage
and are still the original's dots over the redrawn picture.

**The music and the jingles** (`IllusionsEngine::music`, `IllusionsGame::musicRequest`). The table's code leaves its wish in three words and the routine
at `9dc7` hands them to the driver: `f5c2` (negative: change the music; positive: play a jingle; cleared by the routine), `f5c6` (the place, a position
in the module's order) and `f5c8` (which module: 0 `MUSIC.MOD`, 1 `MUSIC2.MOD`); `f5be` is a CD track (which this port plays as the module's tune, the
CD not being there). The routine calls the driver's function 8 (change the music) or 10 (a jingle) with those two numbers. The driver (`SB20.SDR`) has
one player for both modules, so a jingle replaces the music: function 10 puts the music's place by and function 8 made while a jingle plays changes the
place put by; the jingle ends when its tune jumps (Bxx) to its own place (`1fb6`: only in jingle mode; in the music it is a loop) and the driver takes
the put-by music up (`1691`), or when it meets F00 (speed nought, `210b`), which stops the player for good (and the game then asks for its next music
itself: City Jail's lost ball asks tune 22 of the second module, which ends with F00, and a frame later tune 0 of the first). Here two `MusicDriver`s
hold the two modules (`speedZeroStops`, `endOnSelfJump`, `takeFinished`), the one not asked for is silent, and the music comes back at the start of its
place, not the row it was put by at. The driver's function 7 (the game's 9f88, two numbers) was not seen to be asked for in these logs after the
jingle work and is not done. The pan is not done either: the SB2.0's output is mono, so the original has none.

## The Amiga AGA version: a first look

`Pinball Illusions (Europe) (AGA)` is four IPF disks. They read as plain AmigaDOS (`disk-analyse` with capsimg, `xdftool` to unpack; `re/amiga/setup.sh` shows the
tool chain, and the library wants a `libcapsimage.so.5` link). It has **three tables** (disk 2 `Table001.bin`, disk 3 `Table002.bin`, disk 4 `Table003.bin`; the
table chooser's `tables.bin` names "Law 'n Justice" first), the program `main.bin` and `intro.bin` on disk 1, `flipdat1.bin` (the flipper shapes) and the
`music001.bin`. The code files are not Amiga hunks: they begin `TSL!`, a hunk count and a table of (memory flags, size), and each hunk is crunched (`ATN!`, the unpacked
and packed lengths, the data, a 38-byte trailer; the loader `Pinball` takes it apart at `$7be`). `re/amiga/tsl_unpack.py` runs that routine on a 68000
(machine68k) and writes each hunk's body: with it `main.bin` (11 hunks, the code 58 KB), `intro.bin` and the three tables (`Table001.bin` 9 hunks, the
code about 75 KB, the others' alike) unpack whole. A hunk body is the offset of its relocation table, then code or data, then the relocations (the data of
the tables, the pictures and the music, are inside as `SNT!`-marked and plain blocks). What is not done: the 68000 code is a different program from the PC's
(there is no multiplication by the PC's 0x32 or the like to match, so nothing lines up by constants), so finding the ball's step and its constants in it is a
reading of its own, like the Dreams one (`docs/amiga-comparison.md`). Until that is done the PHYSICS row (PC, AMIGA PAL, AMIGA NTSC) is not offered for
Illusions.


## The start-up: what is C++ and what is still the machine's

A table's first start (no cache yet) runs the original program's start-up in the machine of `tools/oracle` to the first ball waiting at the plunger and keeps
the memory (`illusionsSnapshot`, in `src/game/IllusionsStart.cpp`, used by the app and by the tests alike). The aim is that nothing of that is the machine's
(the app loading the game's files straight into the engine, as Dreams and Fantasies do, the referee kept in `tools/oracle` as a developer and test tool).
So far the start-up's heaviest steps are ours, each compared with the original's (0 differ) before it was put in its place: `pictureToPlanes` (933f) and
`pictureToMemory` (93fb), the stage's picture on the card's planes and in memory; `compileStageA` and `compileStageB` (2e35 and 2f14: the loops that write
the stage's drawing code, run from the middle of the routine, `Routine::resume`); `drawFrame64` (16399); `shiftedPlanes` (26fd). The machine also skips its
waits for the retrace and the timer (`Config::skipRetraceWaits`). A cold start is about 1.5 s (it was 25 s); the rest is the original's loading of its files and
the table's own start-up, to be ported the same way, routine by routine.

## Recordings

A game of an Illusions table is kept in `replays/` as `ILLUSIONS-<table>-<score>-<when>.RPL` (`src/engine/illusions/IllusionsRecording`): the table, the balls, the best-score list as the game began, and the keys with the app's frame they came on (a paused frame counts). The table's start-up is the same every time, so that is enough to play it again; the app opens such a file like the other games' recordings, with no scores kept. Tests: `illusions_game_played_again_from_its_keys_ends_the_same_*` (City Jail, Vikings) end on the same frame. Not sent online.

## The Amiga's physics (AGA, unpacked with `re/amiga/tsl_unpack.py`)

The Amiga program is a direct port of the PC's: its main hunk holds the same sine and cosine tables (2048 steps, 16384 scale, at data offsets 0xbc and 0x4bc, as the PC's at 16981 and 16d81) and the same routines in the same order. Found by that:
- `b4ba` is the PC's velocity routine (12c20): the same clamp constants (0xf001, 0xfff), the same table walk, the object's velocity at +0xe/+0x10 and its angle at +0x28.
- `a61c` is the PC's frame of the table's motion (1023e): four passes, each moving every live object (`a7e0` is 10540, `b4ba` 12c20), then the camera (`bc24` is 144ad) and the objects' own step (`b6e8` twice, 133bf). Unrolled four times, as on the PC.
- The play loop (`49c8`) waits for the vertical blank (`91e`), then calls `a618` (which makes the four passes) once. So the Amiga makes four steps a frame at 50 frames a second (PAL) or 60 (NTSC): 200 or 240 steps a second, against the PC's 280 (four a frame at 70 Hz). The same finding as for Dreams and Fantasies, which is that the Amiga table plays slower.

What the app does for AMIGA PAL and AMIGA NTSC: the table's frames run at 50 or 60 a second instead of 70 (the sound's samples per frame follow), and the best scores are kept in their own file. **Not compared:** gravity and the other values the engine reads from the table's files (the same files on both, so they should be the same, but the Amiga's copies were not read), and the Amiga's texts and rules; the claim is the step rate only. The recording keeps the choice (format 2).

## What the checks against the original say (a play-on aid: `ENCORE_PLAYON=<frames>`)

With `ENCORE_PLAYON` the start-up's machine goes on playing the table (flippers mashed, the plunger every 300 frames) after the snapshot, so that `ENCORE_CHECK` sees routines the start-up never calls. On Babewatch, 5,000 frames: `ballFrame` 4,362 calls, 0 differ. On City Jail, 7,000 frames: `targetHit` 2 calls, 0 differ; `tableBonus1` (the bonus screen's table code, 8 million instructions a call, with its frames' waits in it) 3 calls, all differ, in the scratch words at 0x20 and 0x3c, a few table flags (0x283cb, 0x284ca) and about thirty bytes of the back picture (0x8d0xxx, the high bit of a colour: 0x93 against our 0x13) -- the checker compares a routine that runs whole frames of the original (its timer, its drawing) with one that does not, so the difference says only that the original's frames passed; whole games of ours play the bonus screen and go on. `objectsMeet` was not called in 5,000 frames of the original, so it stays unchecked against it.

## Getting to a start-up with no machine (the plan, with what was measured)

The aim: Illusions loads as Dreams and Fantasies do, from the game's files with no emulator in the app. Measured on City Jail (`ENCORE_TOUCH`, a mashed 3,500-frame game): the engine reads 236,527 bytes it did not write first, in 3,306 runs. Matched against the 124 library files: about 175,000 of them are the files' own bytes (the table's sprite libraries, masks, hide and pixel layers, the program's image and the table's code); about 61,000 are made by the start-up (19,000 in the 0x71xxxx-0x76xxxx blocks, 37,000 in 0x8cxxxx-0x8fxxxx, about 1,000 in the program's own data). So the loader has to: (1) do pMAX's work, which is a log of about 1,000 service calls the program makes (`load 'file' as ...`, `block <size> at <address>`: a bump allocator in 4 KB steps with a guard page, selectors every 8), the same for every run of a table; (2) put each file where the original did (the log says where); (3) make the 61,000 derived bytes with the routines that make them. The boot covers about 24,000 distinct instructions of the original; the sound driver's own code (about 5 million of the 11 million instructions still emulated) need not be run at all, since the engine plays the effects itself. Next steps, each checked against the machine's snapshot byte for byte over the bytes the engine reads: the allocator and the file placement; then the derived blocks, routine by routine (the heaviest left are 16494, 6f43, 2ce3, 29155, 9265).

The table's own part of that log (City Jail; the other tables load the same list with their numbers) is short and fixed: `load` of `SB20.SDR`, then `data\sNNN\music.mod` and `music2.mod`, `special\vm_data.mgl`, the five fonts (`data\misc\font1a.m` ... `font3.m`), `anims\allanims.mgl`, `source\tNNN.bpc` and `.rel` (the table's code and its relocations), then for each of the two table halves `linkN`, `pixelsN`, `maskN`, `hideN.m`, `angleN`, then `stage.m`, `stage.c`, `masks\lights.mgl`, `drops.mgl`, `masks.mgl` and `data\misc\flipdat1.m`; between them the sound driver allocates a block for each of the module's samples (the effects' bytes the mixer reads), at 4 KB steps from 0x70e000. A loader of our own does those twenty-odd loads and the allocations in that order; the program's own code that asks for them and then derives the rest (the picture conversion, stage code, tables) is what is still to be ported, routine by routine.

### The start-up with no machine (`src/engine/illusions/NativeStart`)

A table's start-up is made by our own code alone, in about a twentieth of a second, and the app keeps nothing of it (no cache file, no background thread). `nativeSnapshot(library, table, players)` does what the original's program does to reach the first frame of a table, in its order:

1. **The image.** `ILLUSION.386` from the library, its relocations written as the selectors they name (selectors 0x40, 0x48, 0x50, as the extender's loader gives them), the table's number where the program's own table-number routine (`a2c8`) keeps it, and the first settings of the four tables copied from the program's data (8ac to a4: the defaults the first run of the program makes).
2. **`a323`.** The program's data segment and its code made callable through aliases (selectors 0x698 and 0x6a0, kept at `a10b` and `a2bf`), the base of the data at `a113`.
3. **The program's start (`a39c`, `mainPart`), the tables (`a624`), the sound's start, the table (`b048`, `tableStart`).** All are ours (`Boot.cpp`); each was checked against the original's routine with `ENCORE_CHECK`, 0 differ.
4. **`b928`'s work.** The init calls of `b928`, the start screen's frames (the display's sweep `29889`, the view's ease `30114`, the lamps' lists `1048b`), run until the sprites shown are the sprites wanted (the sweep does few at a frame), the key that asks for the game (F1 to F4: the players) left as the keyboard's handler leaves it, and state 2 (`2a976`, `stateStartGame`). The snapshot is taken where state 6 begins.

The extender is a small model (`Start::service`): a block is the next free place of a heap, page-rounded, its size and a page more; a load puts a library file at such a place; each gets the next selector (8 on); a selector's base is looked up; an alias copies a segment; the keyboard's handler is kept. The sound driver and its sample blocks, and the first run's intro and chooser files, are not made (the engine's sound is its own mixer, and none of their bytes is read by the engine), but the places they take are kept (the heap starts again at 0x6ab000 and the selectors at 0x690, and the table's blocks start at 0x80d000 and 0x888) so that every address and selector in the memory is the original's, and the table's program lies above the engine's `kTableCodeBase`.

How it was checked: the snapshot of the original, made in the machine of the referee, is compared with ours at the entries of the stages (`ENCORE_NATIVE_STOP=<entry>`, `ENCORE_NATIVE_STOP_N=<n>`, against the machine's `ENCORE_DUMP_AT=<entry>:<file>`, `ENCORE_DUMP_AT_N`): up to `b928` they are equal byte for byte, apart from the sound driver's own memory. From there the snapshots differ in what depends on how many frames the start screen ran (the timer's count, the view's position, which lamps were last drawn), which is timing in the original, and the engine plays the same from both: the four tables with the flippers mashed end on the same frames (3533, 4498, 3130, 3677) and `illusions_native_start_plays_like_the_originals_on_*` in the tests does the same comparison on two tables. `tools/oracle/IllusionsMachineStart.cpp` keeps the machine's way (`illusionsSnapshotMachine`) as that reference; `encore-illusions-start <folder> <table> <file>` writes a native snapshot.

**The screen's size (2027-01-02).** R (the pause menu's SCREEN) goes Normal, High, Full, Tall as in the other games. Normal is the original's
one window (318 rows of the 600-row table, and the display's strip), which scrolls. High is the same window 110 rows taller (428 rows about the ball's place, as High in the other games is 350 lines against 240; the rows are the card's own, drawn as the rest of the stage is). Full and Tall show the whole table at once with the display beside it or
above it as the options say (`IllusionsGame::wholePicture`): the card's memory holds the whole stage (rows 64 to 663 of it, at 84 units a row), and the game draws the
ball, the flippers and the lamps into all of it, not only the window, so the picture is read from there with no second render; the strip is the window's last 32
rows. Illusions' pixels are square in Normal, High and Tall; Full stretches the picture to 4:3 as the other games' Full does (`tablePixelAspect`), so its round things come out a little squashed and Tall is the size for square dots. The high-resolution layer takes the same picture with its
window at row 0. A replay keeps to the viewer's size, as the other games' do.

**The original's screens, measured in DOSBox (2027-01-02).** Both originals were run in DOSBox Staging (a scratch copy of each GOG install, windowed, sound off) and the mode each sets for a table was read from its log (`docs/measurements/dosbox-screen-modes.txt`).
- Pinball Illusions has a **RESOLUTION** option (its options program, `illusion.bat /o`), which cycles **VGA 360x350** (the default), **SVGA 640x480**, **SVGA 800x600** and **VGA 320x240**. Run on a table: the default sets **VGA 336x350, 70.4 Hz**, DOSBox's pixel aspect 1:0.768 (the picture stretched wider than tall to fill a 4:3 monitor), the table's rows and the dot display below them; **VGA 320x240** sets **320x240, 59.7 Hz, square pixels (1:1)**, with the dot display's 32 rows in its 240 (about 208 rows of table, and the left and right edges of the 336-wide stage cut off). Not run: the two SVGA choices.
- Pinball Fantasies' table, run the same way, is **VGA 320x350, 70.4 Hz, at the same 1:0.768**, with the same layout (its 240-row mode, 320x240 at 1:1, is the one its Normal is, per the earlier work).

So **Illusions has the same two screens as Fantasies and Dreams**: the 350-row one (its default, 336 wide where theirs is 320, with the same stretched pixels) and a 240-row one (320x240, square). Our Normal and High are those two. What our Illusions does not do yet: (1) Normal, High and Tall are drawn with square dots and Full stretched, where the original's 350-row screen is stretched and its 240-row one is square, so High (and the window that is now shown as Normal) should have the 350-row shape; (2) Normal shows the 350-row window's 318 rows, where the original's 240-row screen shows about 208 rows and a camera of its own (the ball is followed over a shorter window); (3) High is 110 rows more than the 350-row window (428), a size neither mode has. The earlier statement here that the original has one window, and that its dots are square, was wrong: the options program was not looked at.

**The original's options (2027-01-02, measured in DOSBox).** `illusion.bat /o` runs the options program, which writes `ILLUSION.CFG` (544 bytes). It has six settings, cycled with Enter (values seen; the screen of the options program lags the keys, so a list may be missing a value):

| Setting | Values seen (the first is the default) | Byte in the file (offset: default, after one step) | In this port |
|---|---|---|---|
| Balls per game | THREE, FIVE | 32: 0x53, 0x52 | yes (the Balls option, 3 or 5) |
| Table angle | NORMAL, HIGH, LOW, VERY LOW | 33: 0x4e, 0x4f (HIGH) | no |
| Scrolling | MEDIUM, SMOOTH, FAST | 34: 0x39, 0x38 (SMOOTH) | no |
| Multiball maximum | SIX, THREE, FOUR, FIVE | 35: 0x35, 0x34 (THREE) | no |
| Tilt sensitivity | NORMAL, EARTHQUAKE | 36: 0x53, 0x52 (EARTHQUAKE) | no (ours is the listing's one) |
| Resolution | VGA 360x350, SVGA 640x480, SVGA 800x600, VGA 320x240 | 37: 0x4e, 0x4f (SVGA 640x480) | Normal, High, Full, Tall (see the screens above) |

The file is a 32-byte header (`SB16.SDR`, and the sound card's numbers) and then the six bytes, followed by the same four letters (`SN95`) repeated to the end of the file, each repeat with the six bytes' later changes carried on (the program copies the block over itself). Not known yet: what the program does with each byte (the values above are the file's, not read in the program), so the effect of an angle, of the scrolling speeds, of the multiball maximum and of the tilt sensitivity is not ported. Not run: the two SVGA resolutions.

Where the options land (read off the listing of `ILLUSION.386`, not yet checked against a run): the program never writes the words of the world's option area; the loader that reads `ILLUSION.CFG`, which the referee machine and our start do not run, fills them. `+0xe38` is the balls of a game (read by 2a976, as above). `+0xe3c` is the divisor of the view's follow rate (`viewEase`'s `idiv` at 30227), so **scrolling** is most likely that word, a larger divisor for the smoother setting. `+0xe3e` is added to the shake count `+0x2a78` at each nudge, the tilt being at 200 (14c3e), so **tilt sensitivity** is most likely that word. `+0xe3a` and `+0xe40` are the offsets added to the thirteen objects' places (b7e5, 13516). `+0xe44` is compared with 5 (`Reset.cpp`, b927), a candidate for the **multiball maximum**; which word the **table angle** sets is not found. In the referee machine's start and in ours (both with the default settings: three balls, normal angle, medium scrolling, six multiballs, normal tilt) the words are `+0xe38` 3, `+0xe3a` 3, `+0xe3c` 3, `+0xe3e` 0x64, `+0xe40` 0, `+0xe42` 0xa, `+0xe44` 1, the same on all four tables, so the default of scrolling "medium" would be a divisor of 3 and the normal tilt a nudge of 100 (two nudges tilt). How the settings get there was looked for and not found: the program reads the config through pMAX (`int 94h`, ah=6 writes the config block that lies at `ds:0x9d` of the program, ah=3, 4 and 5 are the sound driver's), the block's option bytes are not read by any instruction that names their address, so they are read with an index, and the words above are filled from them by code that was not found yet. What is missing for all but the balls is the number each setting gives its word: it is read off the loader, or by running the original with each setting and reading the words.

**The nudges and the tilt (2027-01-02).** The original nudges with Space (up: +0xe7f, which `ballCamera` reads), Left Alt (+0xe7e) and Right Alt (+0xefe), and reads no
arrow (measured: each of the three moves the table's offsets, the arrows' scancodes change nothing). The arrows, which nudge in the other two games, are those
keys here (`pcCode`), and the pad's B and stick (Space) were the up nudge all along. Nudged too hard (+0x2a78 reaching 200 sets +0x2a75) the table tilts: `tableFrame`
ends with 2b8ff, which puts the tilt message (+0x293e) on the matrix and makes the state 9 (`stateTilt`, 2b716): the flippers off (+0x2a7f), the frame's work with the
balls' loss, TILT on the matrix (the record at 2b761) each pass, and at the last ball's loss the end of a ball without a message (2b9f6, `ballEndsNoMessage`: the
state 5). Until then these stopped the table ("2b8ff never seen", leaving it for the menu). Written from the listing, played in `illusions_game_tilts_when_nudged_too_hard...`,
not compared with the referee (its runs never tilted).

**The pause (2027-01-02).** As in the other games: P goes on (no longer any key), Escape asks whether to leave, and the display says what is going on: the question
(REALLY QUIT? Y OR N, or the pad's buttons), GAME PAUSED, P TO UNPAUSE and ASMRD FOR OPTIONS in turn, and a line for what was just changed (MUSIC OFF, RESOLUTION
CHANGED). The display's dots are drawn by `IllusionsGame::drawLine` (the five by seven font of the name entry, a dot of the strip's grid each) over the original's
strip, since the original has no such words. The options that work are kept as the other games keep them (`optionsChanged`): the size of the screen (R) and the
music (M, off silences both modules). The pause menu offers no scrolling, angle or lamps rows and leaves out its GAME page (`PauseMenu`'s `gameSettings`); the reason given here once, that the tables have no angle, was wrong: the original's options program has a TABLE ANGLE and a SCROLLING setting (next section), which this port does not read yet.

