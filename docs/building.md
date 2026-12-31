# Building, options and layout

## Building

The game needs CMake 3.24 or later, a C++20 compiler, SDL3 and OpenGL 4.1. Nothing else: the
pictures are decoded by this project's own PNG reader, and every OpenGL function past 1.1 is
asked of the driver through SDL, so there is no image library and no loader to install.

**macOS** (Xcode command-line tools, `brew install sdl3`; for a build that runs on both Apple
Silicon and Intel, point `-DENCORE_SDL3_FRAMEWORK=` at the official universal `SDL3.framework`
and set `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`):

```bash
cmake -S . -B build
cmake --build build -j
ctest --test-dir build
open "build/Pinball Mirage Anthology.app"
```

The tests that play whole games need the game's files, from `ENCORE_DATA` (Fantasies) and `ENCORE_DREAMS`
(Dreams) or a `FANTASY` folder beside the project, and are skipped without them; `ENCORE_REQUIRE_DATA=1` makes
their absence a failure instead, as the Linux x86_64 job has it when it has the files (see
[The game files in CI](#the-game-files-in-ci) and [own-engine.md](own-engine.md#the-game)).
`tools/ci/run-data-tests.sh <build>` runs all of it: the tests on each release of Fantasies, then the recorded
Dreams games beside PD.EXE (about four minutes).

**Linux** (SDL3 from your distribution, or built from source, plus `libgl1-mesa-dev`):

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
"./build/Pinball Mirage Anthology" --data /path/to/FANTASY
```

**Windows** (Visual Studio 2022, and the SDL3 development files unpacked somewhere):

```bat
cmake -S . -B build -A x64 -DCMAKE_PREFIX_PATH=C:\SDL3-3.4.16\cmake
cmake --build build --config RelWithDebInfo
```

On macOS the shaders and pictures go inside the application bundle; elsewhere they are copied
next to the executable, which is where the game looks for them. Settings and high scores live
in the folder SDL keeps for the platform, under `Encore/Pinball Mirage Anthology`
(`~/Library/Application Support/...`, `~/.local/share/...`, `%APPDATA%\...`), or, with a
`portable.txt` beside the executable (beside the bundle on macOS), in that folder instead; the
PORTABLE option moves everything between the two (`src/core/DataMove.h`).

**The Thor's second panel (Linux).** With the headers of libwayland-client and libdrm (`libwayland-dev`, `libdrm-dev`) the
build can lease the AYN Thor's bottom panel for the dot display in Game Mode (`src/platform/DrmLeaseScreen.cpp`). The libraries
are opened when it is asked for, so neither is needed to run the game; without the headers it builds as before, and
`-DENCORE_DRM_LEASE=OFF` leaves it out. Environment: `ENCORE_SECOND_SCREEN=lease` asks for the lease even with another display,
`ENCORE_SECOND_SCREEN_CONNECTOR=<name>` picks which connector (the first offered otherwise), and
`ENCORE_SECOND_SCREEN_ROTATION=<degrees>` turns the picture where the panel's own word for its mounting is wrong.

The lease is tested without a Thor (`tests/test_lease.cpp`, the `lease` test): a fake compositor written with libwayland-server
and the protocol's code from wayland-scanner offers connectors and answers lease requests, which checks the messages the game
writes by hand (which connector is asked for, a withdrawn one skipped, a refused lease, no compositor). With
`ENCORE_TEST_DRM_CARD=/dev/dri/cardN`, `ENCORE_TEST_DRM_CONNECTOR=<id>` (from `/sys/class/drm/cardN-*/connector_id`) a virtual
card (`modprobe vkms`) is handed over as the lease, which runs the mode set too; the card must not be in use by the desktop's
compositor, which holds its DRM master, so this needs a compositor that leaves it alone (or a text console).
`ENCORE_TEST_DUMP_DIR=<dir>` keeps the panel's picture, for each way of mounting it, as PNG files.

## Command line

| Option | Effect |
| --- | --- |
| `--data <dir>` | folder with the game files |
| `--import <path>` | copy a game in from where you have it, then start: a folder, a zip, a disc image, GOG's Linux installer (`.sh`), or the folder GOG installed. Also by dropping it on the window, or naming it on the command line. See [game-files.md](game-files.md) |
| `--table <1-4>` | open a table directly |
| `--skip-intro` | go straight to the table menu |
| `--res normal\|high\|full\|tall` | screen mode: 320x240, 320x350, or the whole table at once, with 320x350's pixels (full) or square ones for a screen turned on its side (tall) |
| `--crt`, `--no-crt` | CRT look (scanlines, shadow mask, glow); remembered |
| `--hd`, `--no-hd` | the remastered pictures, or the originals; remembered |
| `--trail`, `--no-trail` | the fading ghosts behind the ball; remembered |
| `--hd-dir <dir>` | HD pictures to use instead of the ones fetched from the art site; `--hd-dir assets/hd` shows changes to them at once |
| `--smooth`, `--no-smooth` | soften the one pixel that straddles two source pixels; steadies scrolling (on unless said; SMOOTH SCROLL in the options, kept in `smooth.txt`) |
| `--no-pause-on-focus-loss` | keep a table playing when the window loses focus (otherwise it is paused, as for a controller lost) |
| `--square-pixels` | show the picture unstretched instead of filling a 4:3 screen (SHAPE in the options, kept in `shape.txt`) |
| `--fullscreen`, `--borderless`, `--windowed`, `--scale <n>` | window options; the display is otherwise as it was left last time (`display.txt`: DISPLAY and RESOLUTION in the options and the pause menu) |
| `--screenshot <file>`, `--screenshot-frame <n>` | render one frame to a PNG and quit |
| `--stats` | log, once a second, how long each frame takes |
| `<file.RPL> ...` | play recordings one after another, then stay on the last one's table (dropping one on the program or its window does the same) |
| `--video <dir>` | film the recordings instead: a silent clip of each into `<dir>`, made by ffmpeg |
| `--video-from <s>`, `--video-seconds <n>` | which part of each recording is filmed (default from 12 s, for 9 s) |
| `--verbose` | debug logging |
| `--verbose` | log every step, not only what matters |
| `--help` | the options, and what they do |

## Tools

| Tool | Purpose |
| --- | --- |
| `encore-play <dir> <table> <frames> <seed> [out.png] [out.wav]` | plays games with no window by keys pressed at random, twice and from their recording, and says whether all three came out the same |
| `encore-play <dir> --replay <file.RPL>`, `--verify <file.RPL>` | plays a recording again; or checks it, and answers in JSON (a `DREAMS-*.RPL` from Pinball Dreams' folder) |
| `encore-front <dir> <frames> <out prefix> [--menu <table>] [--keys ...]` | the slides and the menu with no window, frames of it written as pictures |
| `encore-music <dir> <module> <seconds> <out.wav>` | a module of the game's played through the sound driver of ours, into a sound file |
| `encore-extract <dir> <out>` | writes each table's playfield as the original draws it, with every lamp lit and with every lamp out |
| `encore-oracle-table <dir> <table> <frames> ...` | the engine against the original's own program, frame by frame ([own-engine.md](own-engine.md)) |
| `tools/hd_import.py <name>=<picture> ...` | prepares redrawn pictures (trims, resizes to 3x the original) into `assets/hd` |
| `tools/hd_unlit.py <lit.png> <unlit.png> <table dir>` | derives a playfield's lights-off picture from its lights-on one, using the original's lamps (needs `encore-extract` output) |
| `tools/mkico.py <icon.png> <out.ico>` | the Windows icon, compiled into the `.exe`; run once when the icon changes, and commit `packaging/windows/pinball.ico` |
| `tools/mkappicon.py <icon.png> <out.h>` | the window's own icon for the taskbar on Linux and Windows; run once when the icon changes, and commit `src/platform/AppIcon.h` |

## The art site

The remastered pictures and the newest-release notice are served by GitHub Pages from a
separate repository, `kiequoo/pinball-mirage-anthology-art` (branch `gh-pages`, one commit,
force-pushed). `assets/hd` stays the source of truth. The `publish-art` workflow runs when
`assets/hd` changes on `main`, when a release is published, or by hand; it makes the pictures
smaller without changing a pixel (`tools/art/optimize-art.sh`), builds the site
(`tools/art/build-site.sh`: `v1/art`, `art/<sha256>.png`, `v1/release`) and pushes it with the
deploy key in the secret `ART_DEPLOY_KEY`. The set's number is 1000 plus the commits that changed
`assets/hd`, so it only grows. By hand: run the two scripts and push the output folder to
`gh-pages` of the art repository. To try a site locally, serve the built folder
(`python3 -m http.server`) and start the game with `ENCORE_SITE=http://localhost:8000`; the
pictures' URLs in the manifest are the base given to `build-site.sh`, so build it with that
base. `kArtFormat` (`src/game/Art.h`) can't be raised once released games exist: the static site
has one set, which older games would then be given.

## The game files in CI

The tests that play whole games and the Dreams referee need the original games' files, which are not in this
repository. They are kept as **one encrypted archive** (`testdata.tar.enc`, about 5 MB: Fantasies 1994 and Deluxe,
Dreams Deluxe and 1993) in a private repository, `<this repository>-testdata`. The Linux x86_64 job fetches it
(`tools/ci/fetch-testdata.sh`), runs `tools/ci/run-data-tests.sh` (the tests on both releases of Fantasies with the files'
absence a failure, then the referee over every kept Dreams game) and deletes it again. The package step copies only named
files from `build/`, so nothing of it reaches a release. Without the secrets (a fork, a pull request from outside) the
fetch says so and does nothing, and the build runs the tests that need no files, as it always did.

| Secret | What |
| --- | --- |
| `TESTDATA_KEY` | the passphrase of the archive (also in the maintainer's password manager) |
| `TESTDATA_DEPLOY_KEY` | the private half of a read-only deploy key of the test-data repository |

To make or change the archive, with the games imported into scratch folders (`XDG_DATA_HOME=<folder> "Pinball Mirage Anthology"
--import <a game>` writes `FANTASY` and `DREAMS`, one release at a time):

```bash
TESTDATA_KEY=... tools/ci/pack-testdata.sh <Fantasies 1994> <Fantasies Deluxe> <Dreams Deluxe> <Dreams 1993> testdata.tar.enc
# commit it in the test-data repository; to change the key, update the secret too
```

To try the fetching without GitHub: `TESTDATA_KEY=... TESTDATA_SOURCE=<folder holding testdata.tar.enc>
tools/ci/fetch-testdata.sh <dest>` prints the variables `run-data-tests.sh` takes. Amiga disk images are not in it: nothing
reads them yet (the Amiga tests use the Amiga physics on the DOS files).

## When the macOS build gets no runner

GitHub's macOS runners are sometimes all busy, and a macOS job that waits about 15 minutes
without one is given up on: it ends with no steps run (the run's annotation says the job "was not
acquired by Runner"), whatever the code is. The `macOS retry` workflow runs such a job again, up to
three tries. If a release still has no macOS zip, run the `macOS` workflow by hand (Actions, Run
workflow) with the release's tag in `tag`: it builds that tag and attaches the zip to the release.
Changes to `docs` and `*.md` files only don't start the builds.

## Layout

| Path | Purpose |
| --- | --- |
| `src/engine/table` | The tables: the engine the four share, and each one's rules, written from the game's own programs ([own-engine.md](own-engine.md)) |
| `src/engine/audio` | The sound driver the tables and the menu talk to, playing their music modules |
| `src/engine/view` | A table's screen, and what the high-resolution pictures need to know of it |
| `src/engine/game` | A table as the game plays it, recordings of games, and the slides and the menu |
| `src/engine/data`, `src/engine/sim` | Reading a table's files: its pictures, masks and sounds |
| `src/game` | Application shell and the options and high-score files |
| `assets/hd` | Redrawn, high-resolution pictures drawn in place of the originals: the intro's slides, the menu's side panel, table banners and high-score heading, each table's playfield lit and unlit, the plunger, the ball, and one bat for every flipper (`flipper.png`: lying flat, its hinge end on the left, turned, mirrored and coloured for each table in the code, `TableScreen::sharedFlipper`); and, per table, what hides the ball on the playfield and on the ramps (`hides_ball<n>_playfield.png`, `hides_ball<n>_ramps.png`: black hides it, white shows it, pure red is clear plastic it is seen through greyed) |
| `assets/app` | The application icon, built into `icon.icns` at build time |
| `src/gfx`, `shaders` | Indexed framebuffer, palette, OpenGL renderer; `post.frag` presents the picture, `crt-lottes.frag` gives the CRT look, and the shaders are hot-reloaded |
| `src/platform` | SDL3 window, audio device, finding the game files, fetching over HTTP |
| `src/core`, `src/data` | Types, files, PNG, deflate and zip, SHA-256, IFF pictures, the game-version check |
| `tests` | Pure-logic tests, and tests that play full games when the game files are present |
| `docs` | Notes from the reverse-engineering work |
