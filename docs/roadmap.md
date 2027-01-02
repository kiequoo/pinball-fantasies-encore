# Roadmap

What is planned, and what is done. Tick a box (`[x]`) in the same change that finishes the item,
and move anything learned that outlasts the work into the doc it belongs to (`dreams.md`,
`building.md`, ...). It began as a TickTick list; the "Why" and "Done when" lines are the
elaboration, and the details of how are a first guess to be corrected by whoever does the work.

Order below is rough priority: small fixes that make the game feel finished first, then
the larger features, then the build and release work.

## To do

### Small fixes and polish

- [x] **Keep more than 4 high scores**: each table keeps ten, in `scores.txt` beside the DOS files (`TABLEn.HI` stays the
  original's four: 64 bytes, which the game and the DOS programs read as they are). The PC's physics and the Amiga's have a list
  each, and a game played with a cheat is in neither; a score the four have no place for is still asked its initials, and
  shows under BEST SCORES with its date and on the dot matrix's side panel, which chases the next of the ten. How it works:
  `file-formats.md` ("The long list of best scores"), `differences-from-the-original.md`, and, for the next game that
  joins, `rules-interface.md` ("What a game owes the long list"). Ten, not more, because a real table keeps a champion and four
  (Stern's and Williams' manuals) and the original's four, and ten is what the page shows at once and the panel chases.

- [x] **Main menu fills a widescreen display**: the menu's frame was always 640 by 480, so on a 16:9 screen (the Odin 3's) it sat
  in a 4:3 box with black bars. Now the frame is as wide as the window (640 to 1280 dots, 480 high): the page's lists and the
  table banner stay in the middle and the scroll arrows go to the edge. `Menu::frameWidth`, `App::menuWidth`.

- [x] **Display mode and resolution**: DISPLAY (WINDOWED, BORDERLESS, FULLSCREEN: a screen mode of its own) and RESOLUTION
  (the window's size from a list, the screen's own modes in FULLSCREEN, the desktop's in BORDERLESS) on the options page and in
  the pause menu, kept in `display.txt` (a game with only the old `fullscreen.txt` starts as it was, borderless or in a window).
  A new screen mode is put back after ten seconds if it is not kept (right keeps it; A, Enter, Esc, left and the time running out put the old one back), in case the screen cannot show it. F11 still
  goes between the window and the last full screen. The pause menu's old RESOLUTION is now SCREEN, as on the options page. Also
  in both menus, which were flags only: SHAPE (4:3 or square pixels) and SMOOTH SCROLL (on unless `smooth.txt` or `--no-smooth`
  says not). `Window::setDisplay`, `game/DisplaySetting.h`, `App::applyDisplay`. The options page is now sub-pages (GAME,
  VIDEO, SOUND, CONTROLLER, FILES); in both menus left and right choose a value on every row, A steps on to the next value on
  the rows that change live, and on DISPLAY and RESOLUTION (marked `*` until A) A applies the choice, so a screen mode is not
  tried on every step.

- [ ] **Vsync and frame-rate options**: vsync off, on or adaptive, and a frame cap. First find out how a 120 or 144 Hz screen
  shows the 60 Hz game now (frames repeated, or stutter). (The Odin can cap the frame rate itself, so
  a battery saver in the game is not needed there.)

- [ ] **Choose the monitor**: a DISPLAY ON row for more than one screen, remembering the window's monitor and place.

- [x] **Losing focus**: a table in play is paused when the window loses focus (Alt-Tab, the Steam overlay); `--no-pause-on-focus-loss`
  keeps it playing. (A sleeping Odin already freezes the game.) Open: a menu row for it, and lowering the sound instead of pausing.

- [x] **Music and effects volume**: MUSIC VOLUME and EFFECTS VOLUME in SOUND and in the pause menu, in tenths, kept in `volume.txt`.

- [ ] **Remap the controller buttons**: PAD now picks one of two fixed layouts (CLASSIC or SHOULDERS) and BUTTONS the labels; add a
  page to bind each action freely. The pad map already has contexts, so this is mostly a menu on top of it; keyboard rebinding can
  share the same page. Remembered in a file, with a reset.

- [ ] **Brightness or gamma**: a row in VIDEO, for screens that show the dark tables differently (the Odin's, for one).

- [ ] **Accessibility options**: reduce flashing and screen shake, and a larger dot-matrix font.

- [ ] **Nudge sensitivity**: how hard a nudge is, beside the existing RUMBLE strength and switches.

- [ ] **Remember the window position**: with the monitor choice above, reopen where the window was.

- [ ] **Screenshot key**: a key and pad button that save a picture, as `--screenshot` does from the command line.

- [ ] **Confirm before leaving a game in progress**: the pause menu's Leave and Give up are one press away.

- [ ] **Reset to defaults**: one row that puts every setting back, useful now that there are this many.

- [ ] **Per-table settings**: difficulty or ball-save time for each table.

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

- [ ] **One shell for the three games' pause, question and start**: the three games each keep their own copy of what happens
  around the table (pause state, the question, give up, leave, the start keys, the display line, the music and screen settings),
  and that is where they drifted apart. `engine/game/PauseFlow.h` (PR #67) holds the decisions; this moves the state too, into
  a `TableShell` in `engine/game` that each game plugs into through a few hooks: start a game with n players, give up, leave,
  pause and resume, and whether a player may still join.
  - *First PR:* move Dreams and Illusions onto it. Their copies are nearly the same, so it is mostly mechanical. Do it after #67
    is merged, so it starts from a clean main, and keep the behaviour as it is.
  - *Second PR:* Fantasies, which is the item above ("Pinball Fantasies: the shared pause and question"): its engine keeps its own pause and question (it is checked byte for byte against the original's), so the shell talks to it through the same hooks.
  - *The rule after it:* no game has its own code for Escape, the question, the start keys, the pause words or the settings. A game that
    needs something of its own gets a hook, so the difference shows in review. `tests/test_table_behaviour.cpp` is the contract: every
    game runs the same checklist through `PlayableTable` in CI, and a new game does not merge until it passes.
  - *Next after PR #67:* these two items come before other work, because the drift between the games is what the users met.
  - *Not part of it:* the physics and rules of any game. Dreams and Illusions are ported routine by routine and checked against the referee, and stay as they are (the tables are meant to play a little differently; everything around the play is meant to be the same).
  - *Done when:* a change to how Escape, the question or the start keys behave is made once and reaches all three games, and `tests/test_table_behaviour.cpp` checks the shell rather than each game.

- [ ] **Pinball Fantasies: the shared pause and question**: since PR #67 Escape in a game asks first on all three games, and
  `engine/game/PauseFlow.h` holds the rules, but Fantasies still gets there by feeding its engine a P and an
  Escape (`TableGame` `askFirst`, `inject`), because its engine's Escape must stay the original's (it is compared with the referee byte for byte). Two differences remain:
  - the question is the original's scrolling "REALLY QUIT (Y OR N)", not the shared "REALLY QUIT? Y OR N" with the pad's button names;
  - Escape takes about 0.7 seconds to show it (the injected keys are 40 frames apart), where Dreams and Illusions show it at once.
  - *Do:* `TableGame` keeps the paused and asking state itself, draws the question with `pauseflow::line`, pauses the table
    directly, and tells the program only to end the game or leave.
  - *Risk:* it takes over the engine's own pause, so replays and the referee comparison must stay exact. Do it on its own branch, after #67.
  - *Not part of it:* Fantasies builds a new table object for each game (`App::newGame`); Dreams and Illusions keep one. That is
    upstream's design and does not change how it feels.
  - *Done when:* all three show the same question at once, and the table-driven test (`tests/test_table_behaviour.cpp`) and the replays still pass.

- [ ] **Pinball Illusions: the screen sizes as the original's two screens** (measured in DOSBox, see `docs/illusions.md` and `docs/measurements/`).
  - *Now:* Normal shows the 350-row screen's 318 rows with square dots; High shows 110 rows more (428, a size neither original mode has).
  - *Original:* a 350-row screen (336x350, stretched pixels) and, with its RESOLUTION option at VGA 320x240, a 240-row screen (square pixels, about 208 rows of table, its own camera).
  - *Do:* Normal becomes the 240-row screen (320 wide, about 208 rows of table, a camera that follows the ball over the shorter window, as Fantasies' `ViewCamera` does);
    High becomes the 350-row screen with the 350-row pixel shape; the 428-row size goes. Full and Tall stay.
  - *Done when:* screenshots of all three games at Normal, High, Full and Tall on one settings page look alike in proportion, the ball stays in view near the flippers on all four Illusions tables,
    and the Illusions tests pass. Not part of it: the original's two SVGA choices (not looked at), and the speeds of each mode (every table runs at 60 frames a second, as the differences page says).
  - *Also:* the original's other options (`docs/illusions.md`, "The original's options"): table angle (normal, high, low, very low), scrolling (medium, smooth, fast), multiball maximum (3 to 6) and tilt sensitivity (normal, earthquake). First find what the program reads each byte for (the listing, and a run of the referee with each value), then offer each in the pause menu as the other games offer theirs, or say why not.
  - *Loader search (stopped, not finished):* what is known is in `docs/illusions.md`, "The original's options". The option words are `+0xe38` (balls), `+0xe3c` (scrolling's divisor, 3 = medium),
    `+0xe3e` (tilt's nudge, 100 = normal); angle and multiball maximum are not placed. The program's code never writes them by any displacement, and they are not in the library's files,
    so something fills them in another way. Next: the stub's handlers of `int 94h` ah=3, 4 and 6 (unpacked with `tools/illusions/unpack-stub.cpp`, the memory image at offset 0x10100) show what the config
    read returns and where; or run the original with each setting and read the words (the referee's start takes no config yet).
  - *When:* after #67.

### Bigger features

- [~] **Support for Pinball Illusions** (plays; polish left)
  - *Why:* the third game of the trilogy, after Fantasies and Dreams.
  - *Plan:* start as `dreams.md` and `dreams-porting.md` did for Dreams: find out which release is
    the target (the DOS release is probably the one to match, like the other two, as it can be
    checked with a referee under `tools/oracle`), take its files apart (`docs/file-formats.md`),
    write down what is the same as Fantasies and Dreams, and port the tables one at a time,
    picture and ball first, then rules, then display and sound. It is a page of its own in the
    menu, like Dreams, and optional when the files aren't there.
  - *Done so far:* all four tables (City Jail, Babewatch, Extreme Sports, Vikings) play in the app from the main menu, as native tables
    (`IllusionsGame`, `src/engine/illusions`), with the same options as the other two games (players, balls, angle, scroll, CRT, sound, gamepad,
    pause menu, name entry, best scores, recordings and replays, PC and Amiga PAL/NTSC physics). The start-up is ours end to end
    (`NativeStart`, a twentieth of a second, no emulator, no cache); the hosted original player is retired. What runs in the tables is
    ported routine by routine and checked against the original in the referee (`tools/oracle`), and four mashed games end on the
    original's frames. See `docs/illusions.md`.
  - *Done in the jingles PR:* the jingles (`MUSIC2.MOD`) and the music requests (`9dc7`). *Left:* the sound driver's second request (`9f88`, rare); the pan (the original is mono: none); `objectsMeet` and
    `shiftedPlanesCounted` are not yet referee-checked; HD art for the four tables (next item); Illusions in the CI test data (done for
    the games archive; check it is current); the common rules interface of `rules-interface.md` now that a third game exists.
  - *Risk:* the largest item here by far, and the first thing to check is whether the engine of
    Illusions is the Fantasies one or a third. Cut it into a first step that only plays one table
    before promising all of them.
  - *Done when:* the tables play, with their rules and music, checked against the original, with a
    file check like `game-files.md`. Each table ticked in `illusions.md` (new, like `dreams.md`).

- [x] **Illusions: found on the Odin**
  - *Dot matrix position:* done, and looks like the other games' (round dots from the shared renderer, the display turned on one side and the numbers board
    on the other; the numbers board has no bonus multiplier for Illusions, which has no single one to show).
  - *Plunger:* no fault. None is drawn in the launch lane, only the ball, as in the original (a button launches the ball).
  - *Rumble:* no fault. The difference reported was imagined; nothing measured.

- [ ] **HD versions of the four Illusions tables**
  - *Why:* Dreams and Fantasies have HD pictures (art on the project's GitHub Pages, chosen by the HD option); Illusions plays only with the
    original's 336-wide pictures.
  - *Plan:* as for the others: the table's picture as layers for `HdLayer`/`Renderer` (the stage is 384 by 600 in eight bitplanes, see
    `tools/illusions/stage.py`), one HD set per table on the art repo, a download like the others, the HD option switching between them, and
    the dot matrix and sprites kept in step with the scrolling view.
  - *Done so far:* the renderer path, the art for all four stages (Gemini, as for Dreams), the lamps lit and blended (from the game's own lamp sprites),
    HD flippers (two pictures turned about the hinge) and the ball. *Left:* the art on the art site and a download like the others; Babewatch's
    fish (drawn by the table's own code) and the bumpers' and slings' animations are still the original's dots.
  - *Done when:* each table opens with HD art when it is downloaded and falls back to the original's picture when not.

- [ ] **The GOG games have more tables than are implemented**
  - *Why:* the GOG releases of Pinball Dreams and Pinball Fantasies hold many more tables than the four each this game plays
    (noted by the owner from the installed games; not yet counted or checked here).
  - *Plan:* survey first: list every table each GOG release carries (`DREAMS1/`, `DELUXE/`, `PFD/FANTASY`; see `game-files.md`),
    and for each say whether it is a table of the games already ported, one with files of its own, or another game's. Then decide per
    table whether it can use the existing engine (as Stones N' Bones and the Deluxe tables did) or needs work, and put each in this
    list as an item of its own.
  - *Done when:* `game-files.md` lists every table the two releases carry with what is needed to play it, and each is either playing
    (and in the menu) or has its own item here.

- [ ] **Referee the recorded Dreams games**
  - *Why:* a recorded game shows that our engine plays the same game twice, not that it plays it as PD.EXE
    does; only the referee can say that, and until now only on random play, which can reach states a real
    game never does (the prize wheel's hangs on Beat Box, an event Deluxe pushes on Water that reads garbage).
  - *Built:* `encore-oracle-dreams <folder> --replay [--all] <DREAMS-*.RPL>` (docs/dreams.md, "A recorded game
    beside PD.EXE"): the game's keys, in PD.EXE's own frames, given to both; PD.EXE's state machine says which
    stage is run (the serve and a ball lost at their ends, play a frame at a time); with `--all` ours takes
    PD.EXE's value where they part and goes on, as Fantasies' referee does.
  - *Found:* a game began at once on the key, where PD.EXE's attract state takes 97 frames (Deluxe's) for its message, a
    wait and the screen scrolling to the table. Now ours does the same (docs/dreams-flow.md, "A game chosen in the attract
    mode"), agreeing on the frames and, but for the demo ball's leftovers (15 bytes), on the data; the kept recordings
    were made again, as the game they play is a different one. Then the play differences were traced:
    (1) the oracle took PD.EXE's shape-table pointers (`9bba..`, Deluxe's own addresses) into ours, so ours looked up the
    wrong flipper shape; (2) ours set the lamps' rotate flag `8f93` on every flipper key-down, where PD.EXE sets it only
    inside the flipper routine, when both flippers are at rest (`pd:2842`), so a second flipper pressed rotated the lamps
    one time too many; (3) ours began the ball lost as soon as the ball drained and skipped that frame's rules, where
    PD.EXE runs the whole play frame (`1115, 11d3, 131e, 1476`) and sees the drain after it (`pd:069d`). With (2) and
    (3) mended, **play agrees with PD.EXE over every frame the referee reached on all four Deluxe games** (0 places
    differ in play). The serve was then traced the same way (`ORACLE_PLUNGE`, `ORACLE_BALLTRACE`, `ORACLE_RAWAT`,
    `ORACLE_IPAT`, `ORACLE_IPSAT`, `ORACLE_MAPSAT`) and gave, in ours: (4) the start jingle's `after(5)` delayed the serve of
    a game chosen in the attract mode by five frames, because a script waits one step after another; (5) the first ball's
    `pd:0fe0` is done twice, as PD.EXE does (the start's, then the serve's own), so the serve has no lead lamps to count;
    (6) Deluxe's lane begins one frame earlier than ours did, and the frame before it does not step the ball (a 1-frame
    offset in the ball's fall flipped whether a short pull launched it); (7) Deluxe's flippers are off in the lane from
    its fifth frame until the ball is out (`pd:054b` to `pd:05b8`; 1993's are not), and its serve loop rotates the lamps;
    (8) Deluxe's loop is left before its lamps and its message in the frame the ball is out of the lane (one lamp call
    fewer, which was the whole of the inverted blink phases); (9) our first loop frame is also the frame before it
    (`pd:0594`, which has the ball only), so the plunger ran one frame early whenever its key was held into the lane,
    drawing one more pull (the cause of Beat Box ball 3 and Nightmare ball 2 serving 64 and 59 frames apart: the longer
    pull launched the ball into the lane's wall differently) and the nudge ran once too often; (10) the lane's loop clears
    `9bfd` after the nudge (`pd:05aa`); (11) the ball lost clears the ball's drawn bit (`9211`, `pd:1643`) in the stage
    after the drain's own. The oracle also handed PD.EXE only the plunger in the serve; now it gets the nudge and flipper
    bytes too, the nudge a frame earlier than the rest (it is the loop's last routine, `pd:11d3`; ours reads it before
    the ball moves with its push), and the old random-play referee (`ORACLE_FLOW=1 ORACLE_SERVE=1`) still agrees on all
    four tables. **Result:** all eight kept games (four on each rules) agree with their own PD.EXE (the Deluxe ones with the
    GOG release, the 1993 ones with 1993's `PD.EXE` from the 1993 release's files) on every frame count and every byte
    compared in the serve, play, a ball lost and a tilt. The *start* stage still lists 14 to 77 places (the first
    ball's lamps and targets): ours has already done the serve's own `pd:0fe0` where PD.EXE's state 2 has done only the
    start's, and the serve stage that follows agrees to the byte, so they are listed and not counted as a failure.
    1993's referee needed its sound card answered (the MIDI port 0x330/0x331, which its driver waits on for ever) and
    its music driver (`pd:5eea`, `pd:5811`) left out; a recording that stops before a ball's serve (a game the bot
    stopped, not one played out) is no longer run past its end.
    `tools/oracle/check-dreams-replays.sh <build> <Deluxe folder> <1993 folder>` plays them all together (about two
    minutes) and fails if any differs. Diagnostics: `ORACLE_RAWAT`, `ORACLE_IPAT`, `ORACLE_IPSAT`, `ORACLE_MAPSAT`,
    `ORACLE_STEPSAT`, `ORACLE_NUDGELOG`, `ORACLE_NSHIFT`.
  - *The start stage, tried and not done:* splitting ours' first serve from the start (a probe flag that stops after the
    start's own `pd:0fe0` so the compare is at PD.EXE's boundary) and giving ours the state's own steps shows what the
    listed places are. Real differences: ours leaves `8e8d`/`8e8e` at 1/0 where PD.EXE's state has set `8e8d` to 0 before
    its `pd:0d26` and `pd:0fe0` (`pd:02d6`); ours has not run the ball (`pd:1115`, which sets `9214..921a`, `9c45..9c49`
    and the flippers' `9c01..9c0d`) or the maps (`pd:0e45`) by then, which PD.EXE's key-wait loop runs every frame. With
    those three set the start differs in one byte (`3df0`, a lamp flag) on Steel Wheel and not at all on Beat Box, but the
    serve then differs on Ignition and Steel Wheel (the tables whose first reset moves lamps inline, 5 and 8 of them) by up
    to five steps of lamp counters: PD.EXE calls `pd:2c01` 66 and 69 times in the start there, ours 60 + 5 and 60 + 8, and
    where the one call more goes is not found (adding a lamp frame to the state's first turn moves every counter the other
    way). The commit keeps the working serve and play and lists the start's places; the next try starts from the lamp
    call counts (`ORACLE_CLOCK=1` prints them) and PD.EXE's Deluxe listing of `pd:00eb`, not 1993's `pd:01d1`.
  - *Open, the new-ball sound:* on a serve the effect (a 2 s sample, `kNewBallEffect`) starts 130 PD.EXE frames (about
    1.9 s) before the ball is let go into the lane, from PD.EXE's own waits (`pd:04e6`, the referee agrees on the frames),
    and the user hears it as early against the original running in DOSBox. Unmeasured: the sound has never been compared with
    the original running. The original can be driven from here: the GOG `support/gog_com.shlib` runs the system `dosbox`
    (dosbox-staging), plain `xdotool` keys reach its window (Escape through the intro, F4 for Nightmare, Enter to start; never
    Ctrl+Alt+F-keys, which switch the console), Ctrl+F5 saves a screenshot to `~/.config/dosbox/capture` (logged with a time),
    and `pw-record -P stream.capture.sink=true` records the sound. What stops a number: the GOG config fixes 10000 cycles, so
    the original may run below real time, and the half-second screenshots are coarse. Start from a DOSBox at a speed that
    holds 70 Hz and a screenshot every frame, or a recording of the original with its sound.
  - *Still to do:* add games played by a person (the bot's games stop at the first stall and never reach every
    corner). The script runs in CI on Linux x86_64 (`docs/building.md`, "The game files in CI").
  - *Done when:* the referee agrees with PD.EXE over every kept game, on the 1993 and the Deluxe rules.

- [ ] **Referee the rest of Dreams' game flow**
  - *Why:* the serve, ball lost, locked ball, game over, tilt and attract mode are checked against PD.EXE
    (`docs/dreams-flow.md`); these are not.
  - *Plan:* pause (ours is the anthology's own UI, so check the state it leaves, not the screen), the quit
    question (our wording differs from the original's on purpose), best-score name entry, and a new game
    starting from the attract screen. Each as a stage of `tools/oracle/dreams.cpp`, on all four tables and
    both releases.
  - *Done when:* each stage shows no differences, or each difference is listed as deliberate in
    `differences-from-the-original.md`.

- [ ] **Deluxe's data layout as the engine's own**
  - *Why:* the engine uses 1993's addresses and translates Deluxe's to them (`PdDeluxe.inc`); the GOG
    release is the reference, so it should be the other way round.
  - *Plan:* generate named address constants for Deluxe's layout from `PdDeluxe.inc` and the 1993
    constants, replace the raw numbers mechanically, and make `PdMemory::load` translate a 1993 PD.EXE
    into Deluxe's layout. Proof: identical memory traces before and after on both releases, and the referee.
  - *Done when:* the referee agrees on both releases with Deluxe's layout native.

- [x] **Look at the HD Dreams art in the running game**: played with it on a laptop and on the Odin, which found and fixed
  the plunger (it stood half a dot off and drew over the frame when pulled down), the ball vanishing up a ramp on Deluxe (its
  level byte is `0xff`, not 1993's `0xc0`), the ball shaking in the lane and the ball drawn long before PD.EXE draws it. No
  screenshots of every table in every view were kept.

- [ ] **Share what Dreams and Fantasies both do in the shell around the game**
  - *Why:* the two engines have nothing in common in their rules and physics (Fantasies runs Party Land's
    bytecode, about 24,000 lines in `src/engine/table`; Dreams is a port of PD.EXE, about 5,300 in
    `src/engine/dreams`), but the shell around them may be written twice: the pause and quit screens with
    their options, the dot display, scroll and camera, the high-resolution layer's mapping, high-score entry.
    `TableScreen` still holds Dreams-specific lamp code (`DreamsLamps`).
  - *Plan:* first list what `DreamsScreen`/`DreamsGame` and `TableScreen`/`TableGame` each implement, and
    only then move the duplicates into shared code behind `PlayableTable`. Leave the rules and the physics
    alone.
  - *Risk:* Fantasies' recordings must keep replaying exactly (`kept_recordings_play_again_exactly`), so do
    this after the Dreams recording item, which gives Dreams the same guard.
  - *Done so far (the survey, then the first four, each behind the same tests and recordings):* what `TableGame` and
    `DreamsGame` both wrote is now in `engine/game`: `ViewCamera.h` (the screen following the ball, drifting, moved by hand,
    its height and lead), `LeaveFade.h` (the fade of a table that is left; it now also dims Dreams' redrawn pictures, which it
    did not), `ChangeWatch.h` (options and best scores changed, told once) and `PauseOptions.h` (the pause keys' cycling and
    wording for scrolling, screen size and lamps, and now the two lines the pause's display says in turn about the options and
    how to go on).
  - *Also done:* Dreams' flow is out of `DreamsGame` into small classes (`WaitScript`, `NameEntry`, `BonusCount`, `FlowState`,
    `BallFlow`, `GameOver`; see `docs/rules-interface.md`), and the dead Dreams branches and `DreamsLamps` are out of `TableScreen`.
  - *Left:* the pause's timing
    (`composeLine` and `TableGame::frame`'s `pauseFrames_`), the quit question's state (`asking_` / `asksToQuit`) and the name
    entry are written twice, but are tied to each game's own display (the original's program in one, ours in the other), so
    they need the interface item first.
  - *Done when:* no screen or option code is written twice, with the recordings and the referee unchanged.

- [ ] **One interface for a table's rules, for every game**
  - *Why:* both engines already take events in and give lamps, sound, display and score out (`PdRules`'
    events and lamps; Fantasies' `Flow` and `Engine`), but each in its own shape, behind `PlayableTable` only
    for what the app needs. Written down once, a third game (Pinball Illusions, which is only recognised
    for now) or another table could plug in the same way.
  - *Plan:* list what the two give the shell and take from it, after the item on sharing the shell, and
    only then name the common part; the rules and the physics stay each game's own.
  - *Done so far:* the survey is `docs/rules-interface.md`: what each game gives and takes, what is the same in different
    forms, a small `TableStatus` / `TableInput` sketch, and an order (Dreams' flow out of `DreamsGame` first, which is the large
    step) that keeps the referee and the recordings unchanged.
  - *Risk:* the shape that suits one game may force the other's into something it is not. Keep what is
    left over in each game, not in the interface.
  - *Wait for a second user:* the survey and the split of Dreams' flow are done (`docs/rules-interface.md`). `TableStatus` and
    `TableInput` are a guess from two games, so build them when a third game (Illusions, Dreams 2) is started, not before.
  - *Done when:* a table is added to the app through that interface alone, with both referees and the
    recordings unchanged.

- [ ] **(Long term) One data-driven format for tables, with each game's rules as data**
  - *Why:* what the two games have in common may be more than the code shows: objects, events, lamps,
    maps, a ball. One format would let a table be made, or a game's tables be played on another's physics
    (see the item on Dreams on Fantasies' engine), without a port of a program for each.
  - *Plan:* not before the items on sharing the shell, one interface for the rules, and the Amiga
    comparison have shown what is really shared. Then describe one table of one game in the format, and
    play it from that description beside the ported code.
  - *Risk:* the biggest rewrite in this list, and the one that most risks what the ports are for: nothing
    in it would be a direct port of the original, so nothing but the referee would say it is right. Each
    game's ported engine stays as the reference it is checked against.
  - *Done when:* a table played from the description agrees with its original as the ported one does
    (the referee at 0 differences), or the idea is dropped with the reasons written here.

- [ ] **Find out whether Amiga Dreams and Amiga Fantasies are the same engine**
  - *Why:* the same small team made both, and one source says the sequel kept the first game's engine, yet
    the PC versions are built differently (Dreams: one native `PD.EXE`; Fantasies: a bytecode interpreter
    with a program per table). On the Amiga both games have one self-contained program per table, so
    those may be closer. If they are, shared code between the two engines here (see the item on sharing
    the shell) could go further than the screens, and Fantasies' physics options could apply to Dreams.
  - *Plan:* compare Amiga Dreams' Ignition (`PDxA`, unpacked by `re/amiga/pdpp.py`) with Amiga Fantasies'
    Party Land (`pa.c`, from `re/amiga/setup.sh`): the ball step, the bounce, the map lookup and their
    constants first, then how objects and events are laid out. Write down what matches, what is
    similar and what is different in `amiga-comparison.md`.
  - *Done when:* a short verdict in `amiga-comparison.md`: same engine, related, or unrelated, with the
    routines that show it.

- [ ] **Play Dreams' tables on Fantasies' engine, as an option**
  - *Why:* an option beside PD.EXE's own physics and rules (the faithful default, which the referee checks
    against the GOG release, stays as it is). Fantasies' engine has no ball bounce in the plunger lane (PD.EXE's
    ball rebounds about a dot every few frames) and serves a ball within about 5 frames, with no wait for the
    new-ball jingle and message (PD.EXE's is about 6 s). One physics for both games, and the ball handling
    Fantasies has.
  - *Plan:* start from the trial in `cbae57b` (`--dreams-spike`): the picture, walls, gates, flippers, bumpers
    and slingshots read from the player's Dreams files, laid into Fantasies' structures, with Fantasies'
    ball, gravity, bounce and flipper strength. What the trial left out has to come from somewhere: Dreams'
    rules (lamps, jackpots, bonus, locks, each table's events), sound and display. Fantasies' engine is its own
    hand-written routines with each table's scripts and lists as data, and has nothing that runs PD.EXE's
    per-table rules, so either they are called from `PdRules` with the ball's events passed in (as
    `DreamsGame` passes them now), or they are rewritten. The first is far less work, and keeps the rules
    the referee checks. Add it as a menu option like PHYSICS (PC, Amiga PAL, Amiga NTSC).
  - *Risk:* the feel of Dreams changes (its tables were drawn for its own physics), and the referee cannot
    check the option, since there is nothing to compare it with. Decide how a table is judged first (a
    ball that never sticks, rails and ramps that work). Look at the Amiga item above first: if the two
    engines are close, this gets much cheaper.
  - *Done when:* each Dreams table can be played start to finish with the option on, with the ball steady in
    the lane and served at once, and with it off the referee agrees as it does now.

- [ ] **RetroAchievements**
  - *Why:* a goal list on each table gives the games something to chase; RetroAchievements is the
    community's usual way to do it.
  - *Plan:* RetroAchievements gives achievements to emulators through `rcheevos`, which reads an
    emulated machine's memory. This engine isn't an emulator, so the game's own state has to be
    exposed: a table of what the achievement logic can read (score, ball number, lamps, mode), or
    the game raising its own events.
  - *Found (2026-12-31, from blogs, forums and READMEs; RetroAchievements' own docs were not read, so check
    them before building on this):* since early December RetroAchievements lets native ports of recompiled and
    decompiled games use its existing sets, in casual mode only (no hardcore, no leaderboards), unchanged, with
    the port naming itself to the servers. Ports do it by keeping a copy of the original machine's memory
    where the set expects it and running `rcheevos` over that (HarbourMasters' Lighthouse, GT4Recomp, Contra
    Hard Comp). **It is for games that already have a set, and neither of ours has one:** RetroAchievements has
    no MS-DOS or Amiga sets and no pinball set for either (MS-DOS is announced as in development, with no date
    found). Pinball Dreams has sets on Game Boy, Game Gear and PSP, and Pinball Fantasies on Atari Jaguar, but
    those are other games with other tables, not ours. So this route is shut until DOS sets exist and someone
    writes them for these games; the Dreams engine's memory layout (`PD.EXE`'s) would be what to fill then.
  - *The other route, RecompAchievements* (`elripalda/RecompAchievements`, the SDK, and recompachievements.org):
    an open-source SDK and list format, said to be free for any game, where achievements fire from the game's
    own code and not from memory addresses, with profiles and leaderboards on the site, and an optional build
    flag that also reports to RetroAchievements in casual mode. Read the SDK and its list format before
    committing; it needs the game's state exposed read-only (the same one the cabinet mode's web view wants).
  - *Open questions:* needs an account and a login screen; the game sends nothing anywhere today
    and says so in the README, so this must be opt-in and say what it sends. An online check also
    conflicts with the "no data sent" promise unless it is only on when turned on.
  - *Done when:* a first achievement unlocks on a real account, with the option off by default.

- [ ] **Cabinet mode: the dot display on a second screen**
  - *Why:* with two screens (two monitors, or a dual-screen handheld such as the AYN Thor, which runs Armada OS
    like the Odin 3 and so should take the Linux build) the dot display can have a screen of its own and the table
    all of the other, as on a real machine, where the display is apart from the playfield. Today the display is
    drawn in the table's window, under it or turned on its side beside it (`differences-from-the-original.md`),
    and takes room the table could use.
  - *Plan:* give each display a role (table, dot display) and draw each into its own window; SDL 3 lists displays
    and opens a window on each, so no new library. The table's window then is the table alone, and the scrolling
    screen, which already shows 33 more rows when the display is not under it, uses that room. In order: (1) desktop,
    two windows, the dot display on the second with the score, ball and text as the original draws them, and a
    DISPLAY ON choice for which screen; it builds on "Choose the monitor" above. (2) Touch on the display's screen
    for flippers, plunger and nudge, so a handheld's lower screen is a control surface as well. (3) The same display as a
    web page on the local network (needs the game's state, or the display's dots, exposed read-only, as
    RetroAchievements does), so a phone, tablet or the Odin can be the second screen; off by default, local only,
    and said so in the README. (4) The Thor, tested by someone who has one.
  - *Open, not known without a Thor:* whether Armada OS shows the second screen as a display SDL sees, and which
    screen the touches land on. A first run on one should report the display list and where a touch goes. Also the
    shape: the Thor's lower screen is wide and short, and the display is wide and short (33 rows), so it should
    fit; check the size at which the dots stay square and legible.
  - *Risk:* none to the rules or the referee (it only reads what is drawn). The display is drawn for one window now;
    check that it can be drawn into another, in Fantasies' and Dreams' screens both, and the Illusions one to come.
  - *Done when:* with two displays the dot display shows on the second and follows the game, the table fills the
    first, with one display nothing changes, and it is looked at on real hardware.

### Ideas to look at

Less settled than the items above: each is a first guess from a round of ideas (including a look at other
recompilation projects: OpenRCT2, Zelda 64: Recompiled, SpaceCadetPinball, and the RecompLauncher catalogue), to be
checked and cut down by whoever takes it. Any of them that touches input, timing or the recordings must keep
`kept_recordings_play_again_exactly` and both referees unchanged.

- [ ] **A read-only game state, for other things to read**
  - *Why:* cabinet mode's web view, the phone controller, achievements and stream overlays all want the same
    thing: score, ball, lamps, mode and the dot display's dots, out of the game, with nothing going back in.
  - *Plan:* one small struct the shell fills each frame behind `PlayableTable`, and a local-only, off-by-default
    way to read it (a socket or a file), said so in the README. Plugins on top of it (OpenRCT2 has them) only
    after this exists.
  - *Done when:* a small program on the same machine shows the live score and lamps of a running table.

- [ ] **Ghost replays and shareable replays**
  - *Why:* recordings are exact and checked, so a friend's `.RPL` file (or your own best) can be raced as a
    translucent ball trail, and a seed plus keys can be a "daily challenge" with no server.
  - *Plan:* draw a second ball from a recording while another game is played; a short code or file to trade.
    A replay scrubber that rewinds and lets one flipper press be changed (to see where the game parts) is the
    same machinery.
  - *Done when:* a ghost follows its recording's ball exactly while a live game is played, and the live game
    is unaffected.

- [ ] **Resume a game, and practice from a snapshot**
  - *Why:* a handheld that sleeps or runs flat loses a game; and a snapshot of a good moment (a locked ball, a
    multiball ready) can be replayed until it is learned. Zelda 64: Recompiled autosaves; the Illusions engine
    already takes snapshots.
  - *Plan:* find whether the Fantasies and Dreams engines can save and restore cleanly (state, lamps, sound,
    display). A RESUME GAME entry on the menu; a practice slot in the pause menu. A save is a snapshot plus the
    keys since, so recordings keep working.
  - *Done when:* quitting mid-ball and starting again resumes at the same frame, on both games.

- [ ] **Smooth drawing above the game's tick**
  - *Why:* the game ticks at 60 or 70 Hz; on a 120 or 144 Hz screen the ball and flippers can be drawn
    between ticks (Zelda 64: Recompiled does this for the picture only). Complements "Vsync and frame-rate options".
  - *Plan:* draw-only interpolation of what moves, with the logic untouched, so the referee and recordings
    cannot change. Off by default; judge by eye, as there is nothing to compare with.
  - *Done when:* a ball crossing the table is smooth on a 144 Hz screen, and a replay is byte-identical.

- [ ] **Measure and trim input latency**
  - *Why:* a flipper press can wait up to one tick before the engine sees it.
  - *Plan:* a latency test (the screen flashes on a button press, filmed with a phone), then read input as
    late in the frame as is safe. Recordings store input by frame, so how the frame is chosen must not change.
  - *Risk:* the one idea here most likely to disturb replay timing; measure first.
  - *Done when:* a number before and after, and every kept recording still plays exactly.

- [ ] **Skip the waits, and fast-forward**
  - *Why:* the bonus count, the new-ball jingle and message (PD.EXE's wait is about 6 s) and the attract
    screens are dead time; OpenRCT2 has fast-forward.
  - *Plan:* an option, off by default, that skips what the original makes you wait for; recorded in a
    replay like any other option so it plays again the same.
  - *Done when:* with it on a ball is served at once after the last, and with it off nothing differs.

- [ ] **A phone as a controller**
  - *Why:* a phone has touch and an accelerometer, so it can be flippers and a nudge for people whose pad has
    no sensors (see "Use the gyro for tilt and nudge").
  - *Plan:* the state's web page (above) sends back key events only; it asks the phone for motion permission.
    Events go through the usual input path so recordings stay exact. Local network only, off by default.
  - *Done when:* a phone on the same network plays a table, and nudges tilt it by the same rules.

- [ ] **Real pinball cabinets**
  - *Why:* people build cabinets with a TV standing upright, button encoders, an analog plunger and an
    accelerometer board.
  - *Plan:* a rotate-by-90 display option, the plunger on an analog axis (pulled by distance, not time held), an
    accelerometer as the nudge. Shares the display work with cabinet mode.
  - *Done when:* a table is playable upright with an analog plunger. Needs someone with a cabinet to test it.

- [ ] **A lamp and rules explainer**
  - *Why:* the tables are hard to learn and the originals have nothing like it.
  - *Plan:* a pause-menu overlay that points at a lamp and says what lights it and what it is worth, from what
    the ported rules already know, checked by hand against the original.
  - *Done when:* every lamp of one table has a line, found right by someone who plays it.

- [ ] **Art and sound packs**
  - *Why:* Zelda 64: Recompiled has texture packs managed like mods. The HD art is one fixed set on GitHub
    Pages; a pack format would let anyone make another (and recorded music in place of the modules).
  - *Plan:* a pack manifest and a menu to pick the pack, the HD art as the first pack. Packs are the player's
    files and are not shipped here.
  - *Done when:* a second pack can be chosen from the menu without touching the program.

- [ ] **Session statistics and ball heatmaps**
  - *Why:* replays hold everything; BEST SCORES could show games played, time per table, where balls are lost
    and a heatmap of where the ball spent its time. The bot's games could also report stalls and lamps that
    were never lit.
  - *Done when:* a screen shows them for one table, local and read-only.

- [ ] **A web build**
  - *Why:* `IllusionsEngine` and the engines run with no machine; SpaceCadetPinball has a community Emscripten
    port, so it can be done. It also reaches Macs while the macOS build is broken.
  - *Plan:* compile to WebAssembly, with the player's own files loaded in the browser, never uploaded.
  - *Done when:* a table plays in a browser from files the player chooses.

- [ ] **Steam Deck and Flatpak packaging**
  - *Why:* `packaging/linux` has only `install.sh`; the Deck's desktop mode and Linux in general expect a
    Flatpak or an AppImage, with Steam Input set up.
  - *Done when:* a one-click install and a controller layout that works on a Deck.

- [ ] **List the game on RecompLauncher**
  - *Why:* a launcher with one-click install and updates, "bring your own game files", with a "Submit a Game" page,
    listing reimplementations (Aleph One, PsyDoom) beside the console ports. Its readers are mostly on Windows.
  - *Plan:* read its submission rules first; it needs a release per platform and a stable download link.
  - *Done when:* the game is listed and installs from it.

- [ ] **Screen looks: CRT and the original's palette**
  - *Why:* the anthology has the HD art at one end; the other end is the 1990s: scanlines, the VGA palette, the
    Amiga's pixel shape. `shaders/` is there already.
  - *Done when:* a VIDEO row picks the look, and the default is unchanged.

- [ ] **A music player**
  - *Why:* the music is much of why the games are loved; a jukebox of each game's modules, with channel
    scopes, costs little.
  - *Done when:* every installed game's tunes can be played from the menu.

- [ ] **Turn-based play over the network, by replay**
  - *Why:* the engine is exact, so each player can play a ball on their own machine and send the replay; the
    referee can check it. No latency problem and no server of ours.
  - *Risk:* needs somewhere to send files to, which the project does not have; may be better as files passed by hand.
  - *Done when:* two people play a game of alternating balls from files exchanged between them.

### Files and import

- [x] **Remove the code that downloads the game files**: gone; the only network use left is the
  remastered pictures and the release check.

- [ ] **Recognise and import the many versions of each game (PC; the Amiga ones are their own item below)**
  - *Why:* today the game accepts exactly one release of each (Fantasies' 1994 DOS files, checked by
    SHA-256 in `game-files.md`; Dreams' 1993 DOS files) and refuses everything else with little
    explanation. People own other copies, in other shapes: archives, installers, disk images.
  - *The shapes seen so far* (from a real collection, to be the first test set):
    - **DOS, a folder as installed**: Fantasies 1994 (`FANTASY/*.PRG`, `*.MOD`), Dreams 1993
      (`PD.EXE` and friends).
    - **DOS, other releases**: Fantasies 1992 (`pinbllf/21STCENT/FANTASY`, with its `.SDR`
      sound drivers, `PF.EXE`) and the Fantasies Deluxe 1996 installer (`PFD/FANTASY`, a different
      `INTRO.PRG` from the 1994 one). These are different builds, so the data sits at other
      addresses and may need their own tables of offsets, not only a longer checksum list.
    - **Amiga disk images** are a separate item below ("Import the Amiga versions").
    - **Containers**: `.zip`, `.7z`, the old DOS installer (`INSTALL.COM`), and GOG's own installers (a Windows `.exe` and a Linux `.sh`, which hold the files in an archive that has to be opened).
    - **GOG's [Pinball Gold Pack](https://www.gog.com/en/game/pinball_gold_pack)** (the one most
      people will own, so the one to support first). From its store page: DRM-free, 20 tables, run
      in DOSBox Staging, with Pinball Dreams, Pinball Dreams 2, Pinball Illusions, Pinball Fantasies
      (as the Deluxe release, which the per-game DOSBox configs call `PFD`) and Pinball Mania. Two
      things follow. Its Fantasies is probably the Deluxe build rather than the 1994 one, so the
      Deluxe loader matters more than the 1992 one. And Dreams 2, Illusions and Mania are games
      this project does not have at all. What is in the install, and whether Dreams 2 and Mania are
      worth a place, is for whoever does this to check against a real copy; the above is from the
      page and its reviews, not from the files.
    - **Illusions** arrives as one 3.7 MB `illusion.exe`, so it may be a packed or single-file
      release (see the Illusions item).
  - *Plan:*
    1. **Identify, don't assume.** A scanner that takes a folder, archive or disk image and says
       what it is by content hash and size (never by file name): game, platform, region, release
       and what is missing. Keep the known releases in one data table, so a new one is one line.
       Unknown input gets a message naming the closest match and which file differs.
    2. **One reader per container**, behind a common "give me the file named X" interface:
       plain folder, zip (`core/Zip` exists), 7z (decide: add a small reader or ask for a zip),
       ADF, IPF (needs capsimg or a reimplementation; the repo's notes already use it), CD32 ISO.
    3. **One loader per release family**, translating each release's data into what the engine
       already uses. The DOS 1994 loader is the reference; each other release is a loader plus
       offsets, checked by playing it beside the original (`tools/oracle`).
    4. **Import** copies the needed files into the game's folder in the layout the engine expects
       (a screen, `--import <path>` and drag-and-drop on the window), so later starts need no source.
  - *Done so far:* steps 1, 2 and 4 for what is below ticked: the scanner (`src/data/Scanner.cpp`)
    and the table of releases (`Releases.cpp`) tell a release by content from a folder, a zip, a
    disc image, GOG's Linux installer or the folder it installed; `--import`, dropping on the
    window and an import screen (controller-friendly, at first run and under MORE OPTIONS › SYSTEM)
    copy what plays. Step 3 (a loader for each other release) is what is left, starting with
    the GOG Deluxe builds. Fantasies Deluxe is done: its programs are the 1994 ones rebuilt, so it
    plays through a second map of addresses (`re/gendeluxe.py`, `re/genintro.py`). Dreams Deluxe is done too: its
    `PD.EXE` is a rebuild with another layout of the data, which `re/genpd.py` puts back in the 1993
    one when it is loaded (`PdDeluxe.inc`), so the Dreams engine plays it unchanged.
  - *Needs deciding:* which releases are worth supporting. Suggested order: the GOG pack's
    Dreams and Fantasies Deluxe, then other DOS builds of the games already supported (cheap, same engine), then the Amiga versions (they are also what
    the Amiga physics mode copies, `amiga-comparison.md`), then Illusions. Do not promise AGA and
    OCS and CD32 together; each is its own loader.
  - *Done when, per release:* dropping its folder, archive or disk image on the game imports it and
    it plays; a wrong or damaged one says which file is wrong; and its checksums are in
    `game-files.md`. Keep a table of releases here with a tick each:

    | Release | Status |
    | --- | --- |
    | Fantasies, DOS 1994 | [x] supported |
    | Dreams, DOS 1993 | [x] supported |
    | Fantasies, DOS 1992 | [ ] |
    | Fantasies Deluxe, DOS 1996 | [x] supported (GOG copy; the intro's first slide is left out) |
    | Dreams Deluxe, DOS 1996 | [x] supported (GOG copy; the tunes and the effects' pitch are 1993's, see docs/dreams.md) |
    | GOG Pinball Gold Pack (installer or its installed folder) | [~] Linux installer and installed folder are read and told apart; Windows installer (`.exe`) not yet; Fantasies Deluxe and Dreams Deluxe play |
| Dreams 2, GOG (in Dreams Deluxe) | [x] supported from its own `DREAMS2/` folder only (see docs/dreams2.md) |
    | Illusions, DOS | [ ] |
    | Archives: zip | [x] |
| Archives: 7z | [ ] |

- [ ] **Play with only some of the games: only Dreams, only Fantasies, only Amiga** (DOS: done; Amiga: open)
  - *Why:* the game must work with whatever the player owns. **Done for DOS:** the game boots with
    Fantasies only, Dreams only, or both (`Library`, `Menu`; Pinball Dreams' tables run on
    `DreamsGame` and read nothing of Fantasies'). What is left is the Amiga data, and Illusions.
  - *Plan:*
    1. **A library of what is installed, not a fixed pair of folders.** On start, list each game
       and platform found (Fantasies, Dreams, later Illusions; DOS or Amiga), each with its
       tables. The import item above fills this library; the game reads from it.
    2. **The menu follows the library.** Show a page per game that is present and none for the
       rest. With one game installed, go straight to its page. With none, a first-run import screen
       is shown (done); what is left is saying which versions work.
    3. **Don't tie the engine to Fantasies' files.** Find what the engine takes from Fantasies'
       data that Dreams does not carry (the front end's pictures, fonts, intro music, `INTRO.PRG`
       and `MOD2.MOD`, the best-score pages) and give Dreams its own, or fall back to ones that
       don't need the original. A Dreams-only start must not need a single Fantasies file.
    4. **Both platforms of one game.** When DOS and Amiga copies of a game are both present,
       choose which to play per game, and say how that relates to the Amiga *physics* option,
       which today changes the rules on DOS data (`amiga-comparison.md`). Decide whether Amiga
       data plays with Amiga physics always, or can be mixed. Keep high scores and recordings
       apart per version, as they are different games.
  - *Depends on:* "Recognise and import the many versions", which does the finding and reading.
  - *Done when:* each of these starts and plays with nothing else installed, and the menu shows
    only what is there: Fantasies DOS only; Dreams DOS only; Fantasies Amiga only; Dreams Amiga
    only; and no files at all gives a first-run screen, not a crash or an exit (the import screen
    does this; "Dreams DOS only" is what still needs the menu to start on the Dreams page).

- [ ] **Import the Amiga versions**
  - *Why:* the Amiga releases of the three games are common in collections, and the Amiga physics
    mode already copies their rules (`amiga-comparison.md`). Split from the item above because none
    of its work carries over: it is a different kind of container, a different data format and a
    different set of loaders.
  - *The shapes seen so far:* Fantasies (OCS and AGA, Europe and USA, four disks each), Dreams
    (Europe, two disks), Illusions (AGA, four disks), as ADF or IPF, plus a CD32 rip of Fantasies.
    The data is in the disks' own filesystem or a custom format, not DOS `PRG` files.
  - *Plan:* an ADF reader (a disk's filesystem, or its custom format), then IPF (capsimg or a
    reimplementation; the repo's notes already use it), then a loader per family: OCS/ECS, AGA and
    CD32 are each their own, and are not promised together. Decide whether Amiga data always plays
    with Amiga physics or can be mixed, and keep scores and recordings apart per version.
  - *Depends on:* the scanner and release table from the item above (`src/data/Scanner.cpp`,
    `Releases.cpp`), which it adds releases to.
  - *Done when, per release:* dropping its disks on the game imports it and it plays, with its
    checksums in `game-files.md`. Rows, each ticked when done: Fantasies Amiga ECS/OCS;
    Fantasies Amiga AGA (Europe, USA); Fantasies CD32; Dreams Amiga; Illusions Amiga AGA.

- [x] **Support for Pinball Dreams 2** (plays; the referee's last places and PD2's own sounds are in `docs/dreams2.md`)
  - *Why:* it comes with Pinball Dreams in GOG's Pinball Dreams Deluxe (`DREAMS2/` on the same
    disc image), so anyone with the GOG pack already owns it.
  - *The tables* (in the game's order): Neptune, Safari, Revenge of the Robot Warriors and Stall Turn (their attract animations
    are `DELUXE/NEPTUNE.FLI`, `SAFARI.FLI`, `REVENGE.FLI`, `STALLTRN.FLI`).
  - *What is there:* `PD2.EXE` (76 KB), four tables (`TABLE2M.MNG`, `.SFR`, `.STT`, `.UND`; which is
    which is to be checked), with `TBLDETHI/LO` details, `LEVEL1..4.MOD` and `FLIPPERS.SPR`. The
    layout is the Deluxe `DREAMS1/` one, so it should share Dreams Deluxe's loader.
  - *Plan:* once Pinball Dreams Deluxe plays, line `PD2.EXE` up with Deluxe `PD.EXE`, as
    `re/align.py` does for Fantasies' tables, to see how much of the engine is shared. Then port the
    tables one at a time as `dreams-porting.md` did: picture and ball first, then rules, display and
    sound. It gets a page of its own in the menu, shown when its files are there.
  - *Depends on:* Pinball Dreams Deluxe playing.
  - *Done when:* its four tables play with their rules and music, checked against the original with
    `tools/oracle`, each ticked in a new `dreams2.md`.

- [x] **HD pictures for Pinball Dreams 2's tables** (and Pinball Mania's, later)
  - *Why:* Dreams 2 plays with the original pictures only; Dreams' four tables have redrawn ones, so it
    is the odd one out in the menu and with HD on.
  - *Plan:* the same as for Dreams (`dreams.md`, "Making the HD pictures"): a picture per table (lit and unlit), the
    flippers; put on the art's own Pages repo (one set for every player: the art site has no per-game sets, and the
    pictures are not shown without `DREAMS2/`).
  - *Done (engine):* the tables are Dreams' 5 to 8 to the art: `dream_playfield5..8_off/on`, `dream_flipper5..8_left/right`
    (and `dream_hides_ball5..8_*` if a table needs one); the ball is the one shared `dream_ball`. `dreamPlayfieldOff/On` in
    `HdLayer.h`; `--dreams-table 5` to `8` starts one. The bat of Dreams 2 is 49 by 29 dots, in the same 64 by 53 rectangle
    about its axis as Dreams'. The tools (`extract.py`, `prepare.py`, `check.py`, `lamps.py`, `prepare_sprites.py`,
    `finish_sprites.py`, `install_hd.py`, `make_hd2.sh`) take the four names, in the game's order: 5 `neptune`, 6 `safari`, 7 `revenge`, 8 `stallturn`.
  - *Done (art):* all four, made through the Gemini app and checked by `check.py` (colours and edges against the original), with the
    lamps' lit pictures made from the original lamp masks: `assets/hd/dream_playfield5..8_off/on.png`, `dream_flipper5..8_*.png`.
    Published with the rest by `publish-art.yml`.
  - *Done when:* each of the four tables has HD art and shows it with HD on.

### Build and release

- [ ] **Fix the macOS build**
  - *Why:* release v0.1.0 has no macOS zip, so the README's first download link is broken.
  - *Found (2026-12-28):* not the code. Since the last green run the macOS job has never started:
    no steps, no runner, and GitHub's note says the job "was not acquired by Runner of type
    hosted" because of macOS arm64 capacity. It gives up after about 15 minutes. The last green
    run itself waited ten.
  - *Fix:* `macos-retry.yml` runs a job again that never got a runner (three tries, and not when a
    newer run exists, except for a release); the macOS workflow can be run by hand with a `tag` to
    build that release and attach the zip; and docs-only changes no longer start the three
    builds. Then attach the zip to v0.1.0.
  - *For now (2026-12-30):* a run for `v0.1.0` stayed queued with no runner, so the macOS workflow is
    disabled on GitHub (`gh workflow enable macos.yml` turns it back on) and the README has no macOS
    download or badge. Put both back once a release has the zip.
  - *Still to check:* the zip on a real Apple Silicon and a real Intel Mac, which no CI run shows.
  - *Done when:* the macOS job is green on main and a release attaches a zip that starts on both
    an Apple Silicon and an Intel Mac. The README's macOS first-run notes are checked against it.

- [ ] **Android version**
  - *Why:* phones, tablets and handhelds that run stock Android (the Thor and Odin 3 can run Armada OS, but
    others cannot). Also a way to play on a phone with touch controls, which nothing here has.
  - *Plan:* SDL 3 supports Android (its own Gradle project over the NDK), and the engine is plain C++ with no
    system calls beyond SDL, so the first step is a build that opens a window and plays a table from files
    already on the device. Then, in order: (1) the game's files: Android's storage rules mean the import
    screen needs the system file picker (Storage Access Framework) and a copy into the app's own folder, so
    "Recognise and import" must read from a stream, not a path; (2) touch controls for flippers, plunger and
    nudge, laid out per screen size; (3) audio latency and the frame rate on real devices; (4) a signed APK
    in the release, built by CI.
  - *Open:* the gyro and rumble items work through SDL on a pad, but a phone's own vibration and sensors are a
    different path; whether the HD art (a large download) belongs in the app or a download; how a release
    is distributed (a plain APK from GitHub, or a store, which has its own rules for an app that needs
    the player's own game files).
  - *Risk:* touch is a new way to play, so the layout is design work and not only code. The macOS item shows
    CI runners can be the bottleneck; an Android build needs the SDK and NDK on the existing Linux job.
  - *Done when:* a signed APK from a release installs on a phone and a tablet, imports the player's files from
    the file picker, and plays a table with touch controls.

- [x] **Build setup with a private repo**: the games' files are one encrypted archive in the private repository
  `pinball-mirage-anthology-testdata`, fetched with a read-only deploy key; the Linux x86_64 job runs the whole-game tests on both
  releases of Fantasies and the Dreams referee over every kept game, and without the secrets (forks) skips them
  (`docs/building.md`, "The game files in CI"). Left: Windows and macOS do not get the files (the engine is the same code).

## Done

- [x] **Rename the project to Pinball Mirage Anthology** (#19)
- [x] **Store the HD tables and make them downloadable**: art on the project's own GitHub Pages (#20)
- [x] **AI upscaling for Dreams**: redrawn playfields, lamps, flippers and ball for all four tables (#13)
- [x] **Remove the code that uploads scores**: nothing is sent anywhere (#20)
- [x] **Record and replay Dreams games**: a game is saved at its end into `replays/` as `DREAMS-*.RPL`
  (the keys and their frames, the table, the release's rules, the balls and speed, the best scores), played
  again by dropping it on the program or with `encore-play --replay` and `--verify`, and eight bot games
  (each table, both releases) are kept in `tests/recordings/dreams` as a guard (`docs/dreams.md`).
- [x] **Can't quit the game without starting a table**: every screen has a way out by keyboard and by pad
  (the anthology menu's QUIT and Esc twice; a Fantasies table's own question, tested at many moments). Pinball
  Dreams' tables left at once with no game on; they ask first now, as PD.EXE does, and name the pad's buttons.
- [x] **Show the high score table**: BEST SCORES on the anthology menu shows each installed table's, by keyboard
  or pad. A pause-menu entry and showing the table after a game with the new score marked were dropped.
