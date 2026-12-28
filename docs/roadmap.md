# Roadmap

What is planned, and what is done. Tick a box (`[x]`) in the same change that finishes the item,
and move anything learned that outlasts the work into the doc it belongs to (`dreams.md`,
`building.md`, ...). It began as a TickTick list; the "Why" and "Done when" lines are the
elaboration, and the details of how are a first guess to be corrected by whoever does the work.

Order below is rough priority: small fixes that make the game feel finished first, then
the larger features, then the build and release work.

## To do

### Small fixes and polish

- [ ] **Can't quit the game without starting a table**
  - *Why:* Esc in the menu quits, but there is a state (a table opened and not yet started, the
    reported case) with no way out except closing the window. Players on a controller or a
    handheld have no window to close. Reproduce it first and find the other states like it.
  - *Plan:* list every screen and state the game can be in, and check each has a way out with the
    keyboard and with a pad (the pad already quits by holding Back in the menu, `quitHeld_` in
    `App.cpp`). Make Esc / Back on a table that has not been started go back to the menu, and from
    the menu leave the game, with the same Y to confirm the table uses.
  - *Done when:* from every screen, with no game started, the game can be left using only the
    keyboard, and only a pad, without killing it.

- [ ] **Show the high score table**
  - *Why:* the menu has pages of best scores (`Front`'s `Showing::Scores`), but they are only
    reached from the banners with the arrow keys, and it is not clear Pinball Dreams' tables show
    theirs the same way (check). They are easy to miss.
  - *Plan:* give the scores a visible place: an entry in the menu and in the pause menu, reachable
    with a pad. Show all eight tables (four Fantasies, four Dreams), and after a game that makes
    the list, show the table with the new entry marked.
  - *Done when:* a new player can find their scores within a few seconds, from keyboard or pad,
    for every table of both games.

- [ ] **Keep more than 5 high scores**
  - *Why:* each table keeps five, in the DOS game's own format (`TABLEn.HI`, `Config.h`).
  - *Plan:* the original file format has room for five, so more can't go in it unchanged. Keep the
    DOS files as they are, for compatibility and for the portable folder, and add a longer list
    beside them (for instance 20 or 50 per table, with name, score and date), which the screen
    shows by scrolling. Read the old files into it on first run. The menu pages stay at five; the
    full list is the new screen above.
  - *Open question:* whether the scores of the Amiga-physics games are kept apart from the
    others (they are different games, and comparing them is unfair).
  - *Done when:* the sixth best score of a table is still there after restarting, and an old
    `TABLEn.HI` is carried over without losing a score.

- [ ] **Use the gyro for tilt and nudge**
  - *Why:* on a handheld or a controller with motion sensors (Steam Deck, Switch Pro, DualSense,
    Odin) shaking the device is the natural nudge.
  - *Plan:* SDL 3 exposes controller motion through `SDL_SENSOR_GYRO` and `SDL_SENSOR_ACCEL`
    (`SDL_SetGamepadSensorEnabled`, then `SDL_EVENT_GAMEPAD_SENSOR_UPDATE`), so no new library is
    needed. Turn a sharp acceleration into the same nudge Space gives, left, right or up, with a
    threshold and a strength in the options, off by default. It must feed the existing tilt rules
    (the third shake tilts in Amiga physics) rather than bypass them, and a recording
    (`Recording`) must record it like any other nudge so replays stay exact.
  - *Done when:* shaking a DualSense nudges the table and shaking hard tilts it, a replay of that
    game shows the same, and a controller without sensors is unaffected.

### Bigger features

- [ ] **Support for Pinball Illusions**
  - *Why:* the third game of the trilogy, and the one people ask about (the Downloads folder is
    already full of the Amiga disks and the 21st Century release).
  - *Plan:* start as `dreams.md` and `dreams-porting.md` did for Dreams: find out which release is
    the target (the DOS release is probably the one to match, like the other two, as it can be
    checked with a referee under `tools/oracle`), take its files apart (`docs/file-formats.md`),
    write down what is the same as Fantasies and Dreams, and port the tables one at a time,
    picture and ball first, then rules, then display and sound. It is a page of its own in the
    menu, like Dreams, and optional when the files aren't there.
  - *Risk:* the largest item here by far, and the first thing to check is whether the engine of
    Illusions is the Fantasies one or a third. Cut it into a first step that only plays one table
    before promising all of them.
  - *Done when:* the tables play, with their rules and music, checked against the original, with a
    file check like `game-files.md`. Each table ticked in `illusions.md` (new, like `dreams.md`).

- [ ] **RetroAchievements**
  - *Why:* a goal list on each table gives the games something to chase; RetroAchievements is the
    community's usual way to do it.
  - *Plan:* RetroAchievements gives achievements to emulators through `rcheevos`, which reads an
    emulated machine's memory. This engine isn't an emulator, so the game's own state has to be
    exposed: a table of what the achievement logic can read (score, ball number, lamps, mode), or
    the game raising its own events. First find out, from the RetroAchievements side, whether a
    native game with its own set can be listed at all, as their rules are about emulators and
    game IDs; do that before writing code.
  - *Open questions:* needs an account and a login screen; the game sends nothing anywhere today
    and says so in the README, so this must be opt-in and say what it sends. An online check also
    conflicts with the "no data sent" promise unless it is only on when turned on.
  - *Done when:* a first achievement unlocks on a real account, with the option off by default.

### Files and import

- [ ] **Import the game from a PC or an Amiga copy, no download**
  - *Why:* players should never have to fetch the game from the internet, and today they must find
    the exact files and put them in the right folder by hand.
  - *What the code does now:* as far as I can see the game already downloads no game files: the
    only network use is the remastered pictures (`Art.cpp`) and the check for a newer release
    (`Release.cpp`), both over `platform/Http`. So the "remove code to download" half may be done;
    check for leftovers (text in the menu, README lines, a `--download` option) and tick it when
    none is found.
  - *Plan for the import:* a screen, or a command (`--import <path>`), that takes a folder, a zip
    or an installer of the DOS release, checks the files against the checksums in `game-files.md`,
    and copies them into the right folder. Then the same for an Amiga set (ADF or IPF disks), which
    needs the notes in `amiga-comparison.md` (disk-utilities and capsimg are what read IPF).
    Dropping a file or folder on the window already plays `.RPL` files, so the same gesture can
    import.
  - *Done when:* a player with a folder of DOS files, or a zip of them, ends up playing without
    having copied a file by hand, and a wrong release gives a message saying which file is wrong.

### Build and release

- [ ] **Fix the macOS build**
  - *Why:* the macOS workflow (`.github/workflows/macos.yml`) has not been seen to finish: its latest
    runs were still queued when this list was written, so first find out whether it fails or
    only waits. macOS is the first download link in the README.
  - *Plan:* read the failing run's log first. Then check the usual suspects: the SDL3 framework
    from the `.dmg`, the universal (arm64 + x86_64) build, `MacMenu.mm` and `MacPointer.mm` against
    the current SDK, the `Info.plist`, and the "app assembled" checks. Run the whole job on
    `macos-15` and on a pull request, not only on release.
  - *Done when:* the macOS job is green on main and a release attaches a zip that starts on both
    an Apple Silicon and an Intel Mac. The README's macOS first-run notes are checked against it.

- [ ] **Build setup with a private repo**
  - *Why:* the game files, and any art or tools that must not be public, need a home the build can
    use without publishing them. The tests that play whole games already want the original files
    (`ENCORE_REQUIRE_DATA=1` in CI).
  - *Plan:* a private repository (or private release assets) holding what can't be public. CI fetches
    it with a read-only deploy key or token stored as an Actions secret, and builds without it
    when the secret isn't there (forks, pull requests from outside). Keep it out of the public
    release: nothing from it may end up in a build artefact. Document the layout in
    `building.md`.
  - *Open question:* putting the original game's files in any hosted repository, even private,
    is a licensing question of its own; settle that first and prefer keeping only checksums and
    derived test data there.
  - *Done when:* CI on main runs the full tests with the private data, and a fork's CI still passes
    without it.

## Done

- [x] **Rename the project to Pinball Mirage Anthology** (#19)
- [x] **Store the HD tables and make them downloadable**: art on the project's own GitHub Pages (#20)
- [x] **AI upscaling for Dreams**: redrawn playfields, lamps, flippers and ball for all four tables (#13)
- [x] **Remove the code that uploads scores**: nothing is sent anywhere (#20)
