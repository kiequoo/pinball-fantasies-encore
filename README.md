<p align="center"><img src="docs/readme-header.png" alt="Pinball Mirage Anthology" width="820"></p>

# Pinball Mirage Anthology

[![Linux](https://github.com/kiequoo/pinball-mirage-anthology/actions/workflows/linux.yml/badge.svg)](https://github.com/kiequoo/pinball-mirage-anthology/actions/workflows/linux.yml)
[![Windows](https://github.com/kiequoo/pinball-mirage-anthology/actions/workflows/windows.yml/badge.svg)](https://github.com/kiequoo/pinball-mirage-anthology/actions/workflows/windows.yml)

*Pinball Fantasies* (1994) and *Pinball Dreams* (1993), the PC classics by Digital Illusions,
in one game that runs natively on macOS, Windows and Linux. Eight tables with their original
rules and physics, redrawn high-resolution artwork you can switch on and off at any time, an
Amiga physics mode, and game controller support.

## What this project is

Pinball Mirage Anthology is a fork of [Pinball Fantasies: Encore!](https://github.com/pedrocatalao/pinball-fantasies-encore)
by Pedro Catalão, which rewrote Pinball Fantasies' engine from scratch from the DOS game's code.
It keeps that engine and the four Fantasies tables, and goes on from there:

- **Pinball Dreams.** Ignition, Steel Wheel, Beat Box and Nightmare, on a page of their own in the
  menu. They use Pinball Dreams' own physics and rules, rewritten by hand from its program and
  checked against it, not the Fantasies physics ([docs/dreams.md](docs/dreams.md)).
- **Amiga physics.** An option that plays every table, of both games, the way the Amiga versions do
  ([docs/amiga-comparison.md](docs/amiga-comparison.md)).
- **Game controllers,** with rumble, button prompts and a pause menu you can drive from a pad or the
  keyboard, and a choice of where the dot matrix display goes: below or above the table, or turned
  on its side next to it (<kbd>D</kbd>).
- **Redrawn artwork for Pinball Dreams** as well, made with an AI image model and checked against
  the originals (see below).
- **No scores or play data are sent anywhere.** The online high scores of the original project are gone.

The names *Pinball Fantasies* and *Pinball Dreams* belong to their owners. This project is not
affiliated with them, and none of their files are included.

## Built on

- [SDL 3](https://libsdl.org) for the window, OpenGL context, audio and game controllers (zlib licence),
  and OpenGL 4.1 for drawing. There is no other library: pictures are decoded by the project's own PNG
  reader, and OpenGL functions past 1.1 are asked of the driver through SDL.
- libcurl on macOS and Linux (the system's own copy, loaded when needed) and WinHTTP on Windows, to
  fetch the remastered pictures.
- [Pillow](https://python-pillow.org) and [NumPy](https://numpy.org), for the picture tools in `tools`
  and the checks on the pictures before they are published; [oxipng](https://github.com/oxipng/oxipng)
  makes them smaller without changing a pixel.
- Google's Gemini image model, for the Pinball Dreams pictures.
- To take the original programs apart, for the notes in `re` and `docs`: [Ghidra](https://ghidra-sre.org)
  (with BartmanAbyss's Amiga extension), [capstone](https://www.capstone-engine.org),
  [amitools](https://github.com/cnvogelg/amitools), and, for the Amiga disks,
  [disk-utilities](https://github.com/keirf/disk-utilities) with SPS's
  [capsimg](https://github.com/FrodeSolheim/capsimg). None of them is needed to build or play.

## Download

<p align="center">
<a href="https://github.com/kiequoo/pinball-mirage-anthology/releases/latest/download/pinball-mirage-anthology-windows-x64.zip"><img src="https://img.shields.io/badge/Windows-x64-66a8c2?style=for-the-badge&labelColor=14232b&color=66a8c2&logoColor=white&logo=data%3Aimage%2Fsvg%2Bxml%3Bbase64%2CPHN2ZyB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMjAwMC9zdmciIHZpZXdCb3g9IjAgMCAyNCAyNCIgZmlsbD0id2hpdGUiPjxwYXRoIGQ9Ik0yIDMuNWw4LjUtMS4ydjguM0gyek0xMS41IDIuMkwyMiAuOHY5LjhIMTEuNXpNMiAxMS42aDguNXY4LjNMMiAxOC43ek0xMS41IDExLjZIMjJ2OS43bC0xMC41LTEuNHoiLz48L3N2Zz4%3D" alt="Download for Windows (x64)"></a>
<a href="https://github.com/kiequoo/pinball-mirage-anthology/releases/latest/download/pinball-mirage-anthology-linux-x86_64.tar.gz"><img src="https://img.shields.io/badge/Linux-x86__64-66a8c2?style=for-the-badge&labelColor=14232b&color=66a8c2&logoColor=white&logo=linux" alt="Download for Linux (x86_64)"></a>
<a href="https://github.com/kiequoo/pinball-mirage-anthology/releases/latest/download/pinball-mirage-anthology-linux-arm64.tar.gz"><img src="https://img.shields.io/badge/Linux-arm64-66a8c2?style=for-the-badge&labelColor=14232b&color=66a8c2&logoColor=white&logo=linux" alt="Download for Linux (arm64)"></a>
</p>

Unzip it and run it, there's nothing to install.
There is no macOS download for now; on a Mac, [build it from source](docs/building.md).

- **macOS and Windows:** the game isn't signed, so the first time your system will warn you
  before opening it. See [first run on macOS and Windows](#first-run-on-macos-and-windows) below.
- **Linux:** `./install.sh` in the unpacked folder adds the game to your app menu with its icon
  (everything goes under `~/.local`). It's optional, the game runs from the folder too.
- Older versions are on the [releases page](https://github.com/kiequoo/pinball-mirage-anthology/releases).

Found a problem? Please [open an issue](https://github.com/kiequoo/pinball-mirage-anthology/issues),
and attach `log.txt` (and `log-previous.txt`, from the start before) from the game's folder
(see the table below, one level up from `FANTASY`): it says what the game did and what went wrong.

## It needs the original game files

Nothing from the original game is included here. The game reads everything from the 1994 DOS
files: the pictures, the collision maps, the table scripts, the music and the sound effects.

It needs exactly the 1994 disk release, since it reads data from fixed places in those files.
Every file is checked when the game starts, and other releases are refused.
[docs/game-files.md](docs/game-files.md) lists the files and their checksums.

The game doesn't include these files and never downloads them: you supply your own copy.

**Let the game copy them in.** With no game files, the game opens an import screen: pick a place
to look from (home, downloads, GOG Games, a drive), browse to the folder, zip, disc image or GOG
installer, and choose it, or drop it on the window. It works with the keyboard or a controller.
Later, MORE OPTIONS › SYSTEM › IMPORT GAME FILES opens the same screen, to add another game (a new
Pinball Dreams page appears in the menu at once). Without a screen, start it with
`--import <path>`. It looks inside, tells the release by its
contents, and copies what it can play into the folders below, saying what it found. GOG's installer
(`gog_*.sh`) works, and so does the folder it installed, so the installer can be deleted. GOG sells
the games as the [Pinball Gold Pack](https://www.gog.com/en/game/pinball_gold_pack); its *Fantasies
Deluxe* and *Dreams Deluxe* both play (GOG's builds are the reference; see
[the game files](docs/game-files.md) and the [roadmap](docs/roadmap.md)). The Pinball Dreams 2 in
the same pack is recognised, not played yet.

**Or by hand.** Put
`INTRO.PRG`, `TABLE1.PRG` to `TABLE4.PRG`, `MOD2.MOD`, `TABLE1.MOD` to `TABLE4.MOD` and `INTRO.MOD`
in a folder named `FANTASY`, here:

| System | Folder |
| --- | --- |
| macOS | `~/Library/Application Support/Encore/Pinball Mirage Anthology/FANTASY` |
| Linux | `~/.local/share/Encore/Pinball Mirage Anthology/FANTASY` |
| Windows | `%APPDATA%\Encore\Pinball Mirage Anthology\FANTASY` |

A game that was kept under the old name, in `Encore/Pinball Fantasies`, is moved to the new
folder the first time this version starts.

**Either game is enough.** The menu lists the games that are installed and nothing else: Pinball
Fantasies, Pinball Dreams or both, and neither needs the other. For Pinball Dreams' four tables
put the files of its DOS release (1993's, or GOG's *Dreams Deluxe*: `PD.EXE` and the rest) in a
`DREAMS` folder beside `FANTASY` (or alone in the game's folder), or start the game with
`--dreams <dir>`. [docs/dreams.md](docs/dreams.md) has the details.

**Portable.** PORTABLE: YES in the options (under MORE OPTIONS, then SYSTEM) moves all of that, with your
settings, high scores, recordings and the remastered pictures, into the game's own folder,
beside the program (beside the app on a Mac), and PORTABLE: NO moves it back. There's only ever
one copy, so a high score made either way goes with you. A `portable.txt` beside the program is
what marks it, so the game can live on a USB stick or an SD card and go from machine to machine
with its scores. It can't be turned on from the Applications or Program Files folder, from a
read-only place, or without room for the files; on a Mac, move the app somewhere with Finder
before turning it on, since a freshly downloaded app runs from a hidden copy.

## What's in it

**It plays like the original.** Since 1.1.0 Encore runs on its own engine, written from
scratch from the DOS game's code: physics, table rules, dot matrix, music, intro and menu.
Nothing is emulated. While building it, every frame was checked against the original
program running side by side, so the tables behave exactly as they did in 1994. There are a few
small changes on purpose, all listed in [differences from the original](docs/differences-from-the-original.md),
and [the engine notes](docs/own-engine.md) explain how it was made.

**Remastered artwork, not an upscale.** Every playfield, flipper, ball, slide and banner was
redrawn by hand at high resolution, following the original's shapes, colours and lamps. No
filters, no AI. The exception is Pinball Dreams: its four banners and its four tables' playfields (lit
and unlit), flippers and ball were repainted with an AI image model from the originals. Each picture is
checked against its original (shapes, edges, colours), the lit playfields are built from the original's
lamps, and the flippers and ball are drawn inside the game's own outlines. The banners are fitted to the
menu by `tools/dreams_ai_banner.py`. Because the new pictures line up exactly with the old ones, F10 swaps between
them at any moment, even in the middle of a ball.

The redrawn pictures aren't in the download. The first time you run the game it offers to
fetch them (about 50 MB, from this project's own GitHub Pages site, and nothing else is contacted), and later it offers updates when there are new ones. Say no and you
get the original pictures.

**Remastered sound.** The same music and sound effects, halfway between the 1994 sound driver and a
smooth modern player: less metallic edge on the samples but still crisp, stereo that's a little
easier on headphones, and no clicks. AUDIO MIX in the options (or the 0 key) switches to the
DOS sound, or to **Amiga sound**: the same music played as an Amiga 500 plays it, with its
sound chip's way of holding each sample, its left and right channels, and the filter that gives it
its warm tone.

**Amiga physics.** PHYSICS in the options (the seventh line of the first page) plays
every table as the Amiga version does: the ball moves 200 times a second where here it moves
240, so it is slower and floatier, and a shake of the table tilts on the third quick shake. It is
the same tables, rules and sound; only how the ball and the tilt behave change. Pinball Dreams'
tables follow it too, with their own Amiga numbers: 200 steps a second, slower flippers, a nudge
that pushes while the key is held, and a tilt on the third nudge. Each game keeps
the physics it was started with. Games played so are kept and can be played again. How the two compare, and what is
the same, is in [docs/amiga-comparison.md](docs/amiga-comparison.md).

**Four screen sizes,** under Resolution in the options or with R in the pause:

| Size | What you see |
| --- | --- |
| Normal | 240 rows, as in 1994: the screen follows the ball |
| High | 350 rows, as in 1994: more of the table, still following the ball |
| Full | the whole table at once, flat pixels, for a normal screen |
| Tall | the whole table with square pixels, for a widescreen monitor turned 90° |

**Recordings.** Every game you play is saved in a `replays` folder next to your high scores.
Drop a `.RPL` file on the game window to watch it, in your own screen size. Escape stops it.

<p align="center"><img src="docs/readme-compare.png" alt="Stones 'n' Bones, the 1994 picture and the remastered one, a line sweeping between them" width="720"></p>
<p align="center"><em>Stones 'n' Bones: the 1994 artwork on the left of the line, the redrawn one on the right.</em></p>

## Controls

The original key layout.

**In the menu**

| Key | What it does |
| --- | --- |
| <kbd>↑</kbd> <kbd>↓</kbd>, <kbd>Enter</kbd> | choose a table, BEST SCORES, OPTIONS, CREDITS or QUIT |
| <kbd>F1</kbd> – <kbd>F4</kbd> | play a Pinball Fantasies table |
| <kbd>F5</kbd> – <kbd>F8</kbd> | play a Pinball Dreams table |
| <kbd>Esc</kbd> | back to the list; in the list, press twice to quit |

**Playing**

| Key | What it does |
| --- | --- |
| <kbd>Enter</kbd> | start a game, press again before launching to add a player |
| <kbd>F1</kbd> – <kbd>F8</kbd>* | start a game for that many players |
| <kbd>Shift</kbd> <kbd>Ctrl</kbd> <kbd>Alt</kbd> | flippers, left and right (any of the three) |
| <kbd>↓</kbd> | pull the plunger, let go to launch |
| <kbd>Space</kbd> | nudge the table (too much and you tilt) |
| <kbd>M</kbd> | music on or off (stays that way for the next games too) |
| <kbd>P</kbd> | pause |
| <kbd>Esc</kbd> | give up the game, with the ball still at the plunger. With no game on, or over the final scores, leave the table (<kbd>Y</kbd> to confirm) |

\* Or the number keys <kbd>1</kbd> – <kbd>8</kbd>.

While a ball is in play the keys are the game's: the system's own shortcuts (Spotlight, the
emoji on the Globe key, <kbd>⌘</kbd> <kbd>Tab</kbd>, the Windows key, the Sticky Keys question
after five Shifts) wait until you pause.

**Paused**

<kbd>Tab</kbd> opens a menu over the table with all of these and more (and a controller's Start opens it
at once, see below). Choose with <kbd>↑</kbd> <kbd>↓</kbd>, change with <kbd>←</kbd> <kbd>→</kbd> or <kbd>Enter</kbd>;
<kbd>Tab</kbd> or <kbd>Esc</kbd> closes it, and the keys below go on working while it is open.

| Key | What it does |
| --- | --- |
| <kbd>A</kbd> | angle: low, high or higher (steeper, with stronger flippers); Pinball Dreams' tables have none |
| <kbd>S</kbd> | scrolling: hard, medium or soft |
| <kbd>R</kbd> | resolution: normal, high, full or tall |
| <kbd>M</kbd> | music on or off |
| <kbd>D</kbd> | dot matrix below the table, above it (like the Amiga), or turned on its side to the left or right of it, the score on one line, the best score still to beat and its place, the bonus multiplier and the ball upright on the other side (DOT MATRIX in the options) |
| <kbd>↑</kbd> <kbd>↓</kbd>, <kbd>Page Up</kbd> <kbd>Page Down</kbd> | scroll the table by hand (with the menu open, Page Up and Down only) |
| <kbd>F7</kbd> | lamps: all on, all off, back to normal |
| <kbd>F8</kbd> | ball trail on or off |
| <kbd>P</kbd> | back to the game |
| <kbd>Esc</kbd> | give up the game (<kbd>Y</kbd> to confirm) |

**Any time**

| Key | What it does |
| --- | --- |
| <kbd>F9</kbd> | CRT look on or off |
| <kbd>F10</kbd> | redrawn or original pictures (ARTWORK in the options) |
| <kbd>0</kbd> | remastered, DOS or Amiga sound (AUDIO MIX in the options) |
| <kbd>F11</kbd> | full screen or window (on a Mac, <kbd>⌘</kbd> <kbd>F</kbd> too); DISPLAY and RESOLUTION in the options choose window, borderless or a screen mode |

**With a controller**

Any controller SDL knows plays the game; plug it in at any time, and a game pauses if the one
in use goes away. While one is in use, the prompts on screen name its buttons, as PlayStation,
Nintendo or (for any other) Xbox pads have them; if that guesses wrong, BUTTONS under MORE OPTIONS,
then CONTROLS, sets it.

The table below names buttons by where they are on an Xbox pad.

| Where | Buttons |
| --- | --- |
| Menu | D-pad or left stick moves the cursor, A chooses, B or Back goes back; in the list, press twice to quit |
| Options | D-pad up and down, A changes, B leaves |
| At a table | LB / LT and RB / RT flippers, A or D-pad down plunger, B or a flick of the right stick nudges, Start starts a game and then pauses it, Y adds a player before the first launch, Back gives up; with no game on, Back then A leaves the table |
| Paused | Start opens a menu over the table: D-pad up and down choose, left and right (or A) change a setting, or A chooses RESUME, GIVE UP GAME or LEAVE TABLE; B, Y or Start resumes, Back gives up; LB / RB scroll the table |
| Yes or no | A yes, B no |
| Initials | D-pad chooses a letter, A enters it |
| Any time | R3 remastered or original pictures, L3 (when not paused) CRT look |

PAD under MORE OPTIONS, then CONTROLS, changes the layout at the table from SHOULDERS to CLASSIC, as
on the Atari Jaguar: the D-pad is the left flipper, A the right, X the plunger and B nudges. With
Steam Input, choose a Gamepad layout.

The controller rumbles for the bumpers and slingshots, the flippers, the plunger and a lost
ball, and nudges and tilts. The rumble settings, under MORE OPTIONS then CONTROLS, set how hard (OFF, LIGHT or
STRONG) and turn each of those on or off.

**With a controller**

Any controller SDL knows plays, plugged in at any time; a game pauses if it goes away. Buttons
are named by where they are on an Xbox controller.

| Where | Buttons |
| --- | --- |
| Menu | D-pad chooses a table, A plays it, B the high scores, Start the options, Back quits |
| Options | D-pad up and down, A changes, B goes back |
| At a table | LB / LT and RB / RT flippers, A or D-pad down plunger, B or a flick of the right stick nudges, Start starts a game and then pauses it, Y adds a player, Back gives up |
| Paused | X angle, Y scrolling, A resolution, B music, D-pad scrolls, Start back to the game |
| Questions | A yes, B no |
| Initials | D-pad chooses a letter, A enters it |
| Any time | left stick pressed: CRT look, right stick pressed: redrawn or original pictures |

It rumbles for the bumpers and slingshots, the flippers, the launch, nudges and a tilt.

## First run on macOS and Windows

The game isn't signed with a paid developer certificate, so the first time you open it your
system will stop and ask. You only need to do this once.

- **Windows:** when it says "Windows protected your PC", click **More info**, then **Run anyway**.
- **macOS:** when it says the app can't be opened, go to **System Settings → Privacy &
  Security**, scroll down and click **Open Anyway**.

On macOS you can also do it from a terminal instead:

```bash
xattr -dr com.apple.quarantine "Pinball Mirage Anthology.app"
```

## Building it yourself

You need CMake, a C++20 compiler and SDL3, on macOS, Linux or Windows.
[docs/building.md](docs/building.md) has the steps, the command-line options, the extra tools
and a map of the source.

## What's planned

The [roadmap](docs/roadmap.md) lists what is coming (more game versions from PC and Amiga, Pinball
Illusions, a longer high score list, motion-sensor nudging, and more) and what is done.

## Licence

The code is under the [GNU GPL, version 3 or later](LICENSE). The redrawn artwork in `assets`
is under CC BY-SA 4.0, which suits pictures better. [NOTICE.md](NOTICE.md) has the details.

*Pinball Fantasies* and *Pinball Dreams* belong to their owners, and this project isn't affiliated with them. No file
from the original game is included here or in the downloads.
