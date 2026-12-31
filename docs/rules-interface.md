# What a table's rules give the shell, and take from it

A survey for the roadmap item "One interface for a table's rules, for every game". Nothing here is changed yet: it lists what the
two engines do, where they already agree, and where a common interface would force one of them into a shape it does not have.

## The layers today

    app  ──  PlayableTable  ──  TableGame  ──  Flow / Engine / Party Land's bytecode        (Pinball Fantasies)
                            └─  DreamsGame ──  PdRules + PdPhysics + the flow in DreamsGame  (Pinball Dreams)

`PlayableTable` (`engine/game/PlayableTable.h`) is the interface the *app* uses and is already common. What is not common is
what is under it. The shell code that both games needed has been moved to `engine/game` (`ViewCamera`, `LeaveFade`, `ChangeWatch`,
`PauseOptions`); the rest is tied to the way each game is built:

| | Fantasies (`TableGame` over `Engine`) | Dreams (`DreamsGame` over `PdRules`) |
|---|---|---|
| What runs the rules | Party Land's bytecode, run by the engine as the original's program | PD.EXE's routines rewritten in C++ (`PdRules`), with its data segment as the state |
| Where the *flow* is (serve, ball lost, bonus, next ball, game over, names) | in the bytecode (`Flow`, nearly the same for the four tables) | in `DreamsGame` itself, as a script of waits (`Step`, `after`, `until`) |
| The shell (pause, quit, camera, options) | `TableGame` | `DreamsGame`: the same class as the flow |
| Physics | the engine's, per table | `PdPhysics`, which `DreamsGame` calls step by step |

So Fantasies has the shell and the rules in two classes already, and Dreams has them in one. That is the first thing a common
interface needs: Dreams' flow taken out of `DreamsGame` into a class of its own, as `Flow` is for Fantasies.

## What the shell takes from the rules, game by game

| What | Fantasies | Dreams |
|---|---|---|
| The display | 33 rows of the video card's memory (4 planes), drawn by the program | a line of 20 characters (`PdRules::line()`), drawn by `DreamsScreen` in 16 segments |
| The lamps | in the picture: the program draws them into video memory | `lampColours` in PD.EXE's memory, three bytes a lamp, drawn as the table's colours (`TableScreen::DreamsLamps`, used only by `DreamsScreen`) |
| The ball | `Engine::shown()` (place, on the ramps, flippers' pictures) | `fineBall()`, `ballShown()`, `ballOnRamps()` and the level byte, from `DreamsGame` |
| The flippers | `Shown::flipper`, a picture each | up or down (`leftDown_`, `rightDown_`) |
| The score | `Engine::score(p)` (BCD in the program's data) | `DreamsGame::score(p)` (PD.EXE's player records) |
| Whose turn, which ball, how many | `B(at::player)`, `B(at::ball)`, `B(at::balls)` | `player_`, `ballNumber_`, `players_` |
| The sound | the program's own driver (`SoundDriver`: effect, jump, volume) | `playRequests`: effect and jingle numbers left in memory, played from the table's module |
| Best scores | the program's table of 4, read and written by the shell | `PdRules::setBestScores`, written by `putBest` |
| What state the table is in | `waiting()`, `asksToQuit()`, `isPaused()`, `exited()` | `Mode` (Attract, Game, Over, Name), `Phase` (Intro, Lane, Play, Lost), `paused_`, `asking_`, `exited_` |
| How the player acts | `Engine::key(scancode)`: the program's own keyboard handler | `key()` sets `leftDown_`, `rightDown_`, `plungerDown_`, `nudgeDown_`; `giveKeys()` writes them to the memory |

## What the shell gives to the rules

Both take: a frame (a sixtieth of a second), the keys, the options (angle, scrolling speed, music, balls), and the best scores
as they were. Fantasies' rules also take the *screen's row* back (the shell says where it looks, and the program draws what is
there); Dreams' rules do not (the shell draws the whole table and the camera is its own).

## What is the same, in different forms

1. **A game's phases**: waiting for a game, a ball served and waiting, the ball in play, the ball lost, the bonus, the game over,
   the name being typed. Both have all of them; Fantasies keeps them as the bytecode's state, Dreams as `Mode` and `Phase`.
2. **The text on the display**: an options line, the question, "GAME PAUSED", the tilt, the name being typed. Both say it; the
   words are shared since `PauseOptions.h`, but are put where the display wants them in two ways.
3. **The numbers the shell reads**: players, player, ball, the balls there are, each player's score, the best scores.
4. **A recording's events**: key down and up, by frame (`Recording`, `DreamsRecording`), kept in two shapes.

## What is not the same, and should stay each game's

- How the display draws (video memory against segments) and how the lamps are drawn.
- How the ball is hit, the physics, the tables' objects, the rules and the scores they give. The referee and the kept recordings
  hold these, and nothing is to change them.
- The sound's source (a program's driver against numbers left in memory).
- The recordings, which need each game's own state.

## What a common interface could be

Small, read from the shell's side, and filled in by each game:

    struct TableStatus {          // what the shell reads, a frame at a time
      Phase phase;                // Waiting, Serving, Playing, Lost, Bonus, Over, Name, Left
      int players, player, ball, balls;
      std::array<Bcd, 4> scores;
      bool tilted;
      std::string_view line;      // the display's words, if it has a line of text (Dreams), else empty
    };

and, to the rules, a `TableInput` (the flippers, the plunger, the nudges and the tilt, by frame; options and best scores at
start). With those, the quit question, the name entry and the pause's timing, which both write now, could be one class that
asks a `TableStatus` where it is and a `TableInput` to act. The picture, the lamps and the sound stay behind each game's own
screen and driver.

## What a game owes the long list of best scores

The long list (`scores.txt`, ten a table: `file-formats.md`) is kept by the app and the menu, which know nothing of a game's rules.
A game that joins (Illusions, Dreams 2) is on it by meeting this, which both games do now (Fantasies in `Flow.cpp`, Dreams in
`GameOver.cpp`):

1. **Take a floor.** `Setup::longFloor`, an optional `Bcd`: the score a game must beat to be in the list (nought while it has room).
   None means the game is the original's, and it must be, to the byte: the referee and every kept recording run so.
2. **Ask for initials above it.** A score above the floor that takes no place among the game's own best scores is asked its
   initials as the original asks, but not put among its own; the letters are kept, not written into its table. Not asked in a game
   played with a cheat (`PlayableTable::playedWithCheats`).
3. **Report the games that end.** `PlayableTable::takeFinishedGames` gives each game's `Recording::Game`: every player's score
   and, in `names`, every player's initials (zeros for none) when a floor was set. A table that plays several games in a row (as
   Dreams' does) must give each, not only the first that its recording keeps; `setLongFloor` gives it the new floor between games.
4. **Keep the floor in the recording.** An optional trailer of the file (the floor, then the names of each game) so that a game
   played back asks what it asked then. A recording made without a floor is byte for byte as it was.
5. **Fill in `BoardGame::inGame`** while a game is played, so that the side panel chases the list.

The app does the rest: it picks the list by the game's physics, adds the scores with the date, and shows them.

## An order that keeps the referee and the recordings unchanged

1. Move Dreams' flow out of `DreamsGame` into its own class (`DreamsFlow`), whose only public surface is what the shell reads
   above. `DreamsGame` keeps the shell. Done when the referee is "same" for all 8 kept games and the engine tests pass.
   *Done so far, in `engine/dreams`:* `WaitScript` (the script of waits), `NameEntry` (the initials typed, and where a score
   ranks), `BonusCount` (the bonus counted), `FlowState` (where the flow is: mode, phase, players, balls, the ball hidden or
   held), `FlowCodes.h` (PD.EXE's addresses and the jingle and effect numbers the flow uses) and `BallFlow` (a ball served,
   lost, a locked ball given back or another served, and the next player or ball) and `GameOver` (the names asked for, each score
   shown, the way back to the attract mode). Each holds the memory, the rules and the script as their owner holds them
   (the rules are made again with each game) and calls back where the game's own part comes in: a frame of the ball, the next
   ball. *Left in `DreamsGame`:* choosing a game from the attract mode and `startGame`, `finish`/`endGame` (which end and make
   the machine again), and the per-frame code (`pdFrame`, `rollBall`, `giveKeys`), which are what the shell and the ball's physics meet.
2. Name `TableStatus` and `TableInput` from the two, with `TableGame` filling `TableStatus` from the engine's memory.
3. Move the quit question, the name entry and the pause's timing behind them (the roadmap's "Left" in the shell item).
4. Then move `DreamsLamps` out of `TableScreen` into `dreams/` (it is only `DreamsScreen` that uses it).
5. A third game (Pinball Illusions) or Dreams 2 then writes a flow and a screen, and gets the shell as it is.

## Risks

- Step 1 is the large one: `DreamsGame` is about 1,300 lines (and its header 285), and its script of waits is what the referee holds frame by frame.
  Do it in small moves, each run against `tools/oracle/check-dreams-replays.sh`.
- `TableStatus` is a guess from two games. If Illusions does not fit it, it is the guess that changes, not the game.
